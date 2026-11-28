#include "App.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <deque>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <guayaba/Guayaba.hpp>
#include <guayaba/Scene/SceneManager.hpp>

#include "AppState.hpp"
#include "ArduinoService.hpp"
#include "BuildReport.hpp"
#include "Config.hpp"
#include "EditorLauncher.hpp"
#include "EditorRunner.hpp"
#include "FileActions.hpp"
#include "Search.hpp"
#include "SerialMonitor.hpp"
#include "TreeModel.hpp"
#include "Ui/TreeView.hpp"

namespace gatu {

namespace {

namespace fs = std::filesystem;
using namespace guayaba;

constexpr int ACTIVITY_LINES = 800;
constexpr int SERIAL_BAUDIOS[] = {9600, 19200, 38400, 57600, 115200};

std::string timestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%H:%M:%S", &local);
    return buffer;
}

std::string shorten(const std::string& text, std::size_t maximum) {
    if (text.size() <= maximum) return text;
    return "..." + text.substr(text.size() - (maximum - 3));
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::string tail_lines(const std::string& text, int count) {
    const std::vector<std::string> lines = split_lines(text);
    if (lines.empty()) return {};

    const int start = std::max(0, static_cast<int>(lines.size()) - count);
    std::string out;
    for (int index = start; index < static_cast<int>(lines.size()); ++index) {
        if (!out.empty()) out += "\n";
        out += lines[static_cast<std::size_t>(index)];
    }
    return out;
}

void style_panel(PanelContainer& panel) {
    StyleBox& box = panel.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);
}

void style_button(Button& button, const std::string& normal, const std::string& hover,
                  const std::string& text_color = "BLACK") {
    button.get_stylebox(ButtonState::Normal).set_background_color(normal);
    button.get_stylebox(ButtonState::Normal).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(ButtonState::Hover).set_background_color(hover);
    button.get_stylebox(ButtonState::Hover).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(ButtonState::Pressed).set_background_color(hover);
    button.get_stylebox(ButtonState::Pressed).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(ButtonState::Disabled).set_background_color("BRIGHT_BLACK");
    button.get_stylebox(ButtonState::Disabled).set_content_margin(1, 0, 1, 0);

    button.set_text_color(ButtonState::Normal, text_color);
    button.set_text_color(ButtonState::Hover, text_color);
    button.set_text_color(ButtonState::Pressed, text_color);
    button.set_text_color(ButtonState::Disabled, "WHITE");
}

void style_line_edit(LineEdit& edit) {
    StyleBox& box = edit.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);
    edit.set_text_color("WHITE");
    edit.set_placeholder_color("BRIGHT_BLACK");
}

void style_list(ListView& list) {
    StyleBox& box = list.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(0, 0, 0, 0);
    list.set_text_color("WHITE");
    list.set_selection_background_color("BLUE");
    list.set_selection_text_color("BRIGHT_WHITE");
}

void style_scroll(ScrollView& view) {
    StyleBox& box = view.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);

    view.get_track_stylebox().set_background_color("BRIGHT_BLACK");
    view.get_handle_stylebox().set_background_color("WHITE");
}

struct FqbnOption {
    std::string label;
    std::string fqbn;
};

std::vector<FqbnOption> known_fqbns() {
    return {
        {"Nano (bootloader viejo)", "arduino:avr:nano:cpu=atmega328old"},
        {"Nano (bootloader nuevo)", "arduino:avr:nano"},
        {"Uno", "arduino:avr:uno"},
        {"Mega 2560", "arduino:avr:mega"},
        {"Leonardo", "arduino:avr:leonardo"},
        {"Micro", "arduino:avr:micro"},
    };
}

void append_unique(std::vector<std::string>& values, const std::string& value) {
    if (value.empty()) return;
    if (std::find(values.begin(), values.end(), value) == values.end()) {
        values.push_back(value);
    }
}

std::string usage_bar(long used, long maximum, int width = 10) {
    if (used < 0 || maximum <= 0) return std::string(static_cast<std::size_t>(width), ' ');
    const double fraction = std::min(1.0, static_cast<double>(used) / maximum);
    int filled = static_cast<int>(fraction * width + 0.5);
    filled = std::clamp(filled, 0, width);

    std::string bar;
    for (int index = 0; index < width; ++index) {
        bar += index < filled ? "█" : "░";
    }
    return bar;
}

const char* memory_color(long used, long maximum) {
    if (used < 0 || maximum <= 0) return "BRIGHT_BLACK";
    const double fraction = static_cast<double>(used) / maximum;
    if (fraction >= 0.90) return "BRIGHT_RED";
    if (fraction >= 0.75) return "BRIGHT_YELLOW";
    return "BRIGHT_GREEN";
}

std::string shorten_text(const std::string& text, std::size_t maximum) {
    if (text.size() <= maximum) return text;
    return text.substr(0, maximum - 3) + "...";
}

std::string trim_copy(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

class AppController : public Script<Node> {
private:
    enum class OverlayMode {
        None,
        Help,
        Settings,
        Search,
        NewSketch,
        Text,
        ConfirmDelete,
        Actions,
    };

    enum class TextPurpose {
        Rename,
        Duplicate,
        CustomFqbn,
    };

public:
    AppController(std::shared_ptr<SharedState> state, Config config, fs::path root)
        : state(std::move(state)), config(std::move(config)), root_path(std::move(root)),
          model(std::make_unique<TreeModel>(root_path, this->config.max_depth,
                                            this->config.show_hidden)) {
        service = std::make_unique<ArduinoService>(this->state, this->config);
        baud_index = nearest_baud_index(this->config.baud);
    }

    ~AppController() override {
        monitor.stop();
    }

    void on_attached() override {
        background = node->get_node<PanelContainer>("bg");
        header = node->get_node<Label>("bg/main/header");
        board_label = node->get_node<Label>("bg/main/split/right/rightbox/board");
        flash_label = node->get_node<Label>("bg/main/split/right/rightbox/flash");
        ram_label = node->get_node<Label>("bg/main/split/right/rightbox/ram");
        activity_title = node->get_node<Label>(
            "bg/main/split/right/rightbox/activity_title");
        job_label = node->get_node<Label>("bg/main/split/right/rightbox/job");
        status_label = node->get_node<Label>("bg/main/status");
        activity_label = node->get_node<Label>(
            "bg/main/split/right/rightbox/activity/activity_label");
        activity_scroll = node->get_node<ScrollView>("bg/main/split/right/rightbox/activity");
        problems = node->get_node<ListView>("bg/main/split/right/rightbox/problems");

        help_overlay = node->get_node<PanelContainer>("help_overlay");
        help_text = node->get_node<Label>("help_overlay/help_box/help_text");
        help_footer = node->get_node<Label>("help_overlay/help_box/help_footer");

        settings_overlay = node->get_node<PanelContainer>("settings_overlay");
        settings_list = node->get_node<ListView>("settings_overlay/settings_box/settings_list");
        settings_footer =
            node->get_node<Label>("settings_overlay/settings_box/settings_footer");

        search_overlay = node->get_node<PanelContainer>("search_overlay");
        search_query = node->get_node<LineEdit>("search_overlay/search_box/search_query");
        search_results =
            node->get_node<ListView>("search_overlay/search_box/search_results");
        search_footer =
            node->get_node<Label>("search_overlay/search_box/search_footer");

        new_overlay = node->get_node<PanelContainer>("new_overlay");
        new_templates = node->get_node<ListView>("new_overlay/new_box/new_templates");
        new_name = node->get_node<LineEdit>("new_overlay/new_box/new_name");
        new_footer = node->get_node<Label>("new_overlay/new_box/new_footer");

        text_overlay = node->get_node<PanelContainer>("text_overlay");
        text_title = node->get_node<Label>("text_overlay/text_box/text_title");
        text_edit = node->get_node<LineEdit>("text_overlay/text_box/text_edit");
        text_footer = node->get_node<Label>("text_overlay/text_box/text_footer");

        confirm_overlay = node->get_node<PanelContainer>("confirm_overlay");
        confirm_label = node->get_node<Label>("confirm_overlay/confirm_box/confirm_label");
        confirm_footer = node->get_node<Label>("confirm_overlay/confirm_box/confirm_footer");

        actions_overlay = node->get_node<PanelContainer>("actions_overlay");
        actions_list = node->get_node<ListView>("actions_overlay/actions_box/actions_list");
        actions_footer =
            node->get_node<Label>("actions_overlay/actions_box/actions_footer");

        filter = node->get_node<LineEdit>("bg/main/split/left/leftbox/filter");
        tree = node->get_node<TreeView>("bg/main/split/left/leftbox/tree");

        monitor_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/monitor_row/monitor_button");
        baud_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/monitor_row/baud_button");
        compile_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/actions/compile_button");
        upload_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/actions/upload_button");
        cancel_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/actions/cancel_button");
        quit_button = node->get_node<Button>(
            "bg/main/split/right/rightbox/actions/quit_button");

        refresh_header();

        if (auto* edit = filter.get()) {
            edit->set_placeholder("Buscar sketch...");
            edit->connect_script_signal("text_changed", this,
                                        &AppController::on_filter_changed);
            edit->connect_script_signal("text_submitted", this,
                                        &AppController::on_filter_submitted);
        }

        if (auto* view = tree.get()) {
            view->on_expand = [this] { expand_selected(); };
            view->on_collapse = [this] { collapse_selected(); };
            view->connect_script_signal("selection_changed", this,
                                        &AppController::on_tree_selection);
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_tree_activated);
        }

        auto clicked = [this](NodeRef<Button> button, void (AppController::*handler)()) {
            if (auto* concrete = button.get()) {
                concrete->connect_script_signal("clicked", this, handler);
            }
        };

        clicked(compile_button, &AppController::compile_selected);
        clicked(upload_button, &AppController::upload_selected);
        clicked(cancel_button, &AppController::cancel_job);
        clicked(quit_button, &AppController::quit);
        clicked(monitor_button, &AppController::toggle_monitor);
        clicked(baud_button, &AppController::cycle_baud);

        if (auto* view = problems.get()) {
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_problem_activated);
        }
        if (auto* view = settings_list.get()) {
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_settings_activated);
        }
        if (auto* edit = search_query.get()) {
            edit->set_placeholder("Buscar en los archivos...");
            edit->connect_script_signal("text_submitted", this,
                                        &AppController::on_search_submitted);
        }
        if (auto* view = search_results.get()) {
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_search_activated);
        }
        if (auto* view = new_templates.get()) {
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_template_activated);
        }
        if (auto* edit = new_name.get()) {
            edit->set_placeholder("Nombre del sketch");
            edit->connect_script_signal("text_submitted", this,
                                        &AppController::on_new_name_submitted);
        }
        if (auto* edit = text_edit.get()) {
            edit->connect_script_signal("text_submitted", this,
                                        &AppController::on_text_submitted);
        }
        if (auto* view = actions_list.get()) {
            view->connect_script_signal("item_activated", this,
                                        &AppController::on_action_activated);
        }

        active_editor = resolve_editor(config.editor);
        log_line("[info] raiz: " + root_path.string());
        log_line("[info] FQBN: " + config.fqbn);
        log_line("[info] editor: " + active_editor);

        for (const std::string& warning : config.warnings) {
            log_line("[config] " + warning);
        }

        rebuild_tree();
        refresh_from_shared();
        update_status();
        flush_activity();
    }

    void on_enter_tree() override {
        if (auto* view = tree.get()) view->grab_focus();
    }

    void on_process(double delta_time) override {
        refresh_accumulator += delta_time;
        if (refresh_accumulator < 0.1) return;
        refresh_accumulator = 0.0;

        drain_serial();
        refresh_from_shared();
        update_header_status_expiry();
        update_status();
        flush_activity();
    }

    void on_unhandled_input(const InputEvent& event) override {
        if (!event.is_key() || !event.pressed || event.ctrl || event.alt) return;

        if (overlay != OverlayMode::None) {
            handle_overlay_key(event);
            return;
        }

        switch (event.key) {
            case Key::C: compile_selected(); break;
            case Key::U: upload_selected(); break;
            case Key::S: upload_and_monitor(); break;
            case Key::M: toggle_monitor(); break;
            case Key::R: rescan_tree(); break;
            case Key::E: edit_selected(); break;
            case Key::N: open_new_sketch(); break;
            case Key::A: open_actions(); break;
            case Key::G: open_search(); break;
            case Key::P: toggle_problems(); break;
            case Key::Q: quit(); break;
            case Key::F1: open_help(); break;
            case Key::F2: open_settings(); break;
            case Key::TAB:
                if (event.shift) {
                    FocusManager::get_instance().focus_prev();
                } else {
                    FocusManager::get_instance().focus_next();
                }
                break;
            case Key::ESCAPE: {
                if (auto* edit = filter.get(); edit != nullptr && edit->is_focused()) {
                    edit->release_focus();
                    if (auto* view = tree.get()) view->grab_focus();
                } else if (auto* view = problems.get();
                           view != nullptr && view->is_focused()) {
                    if (auto* tree_view = tree.get()) tree_view->grab_focus();
                }
                break;
            }
            case Key::UNKNOWN:
                // '/' and '?' are not in Key's named set; they arrive as text.
                if (event.text == U'/') {
                    if (auto* edit = filter.get()) edit->grab_focus();
                } else if (event.text == U'?') {
                    open_help();
                }
                break;
            default:
                break;
        }
    }

private:
    std::shared_ptr<SharedState> state;
    Config config;
    fs::path root_path;

    std::unique_ptr<TreeModel> model;
    std::unique_ptr<ArduinoService> service;
    SerialMonitor monitor;
    int baud_index = 0;

    NodeRef<PanelContainer> background;
    NodeRef<Label> header;
    NodeRef<Label> board_label;
    NodeRef<Label> flash_label;
    NodeRef<Label> ram_label;
    NodeRef<Label> activity_title;
    NodeRef<Label> job_label;
    NodeRef<Label> status_label;
    NodeRef<Label> activity_label;
    NodeRef<ScrollView> activity_scroll;
    NodeRef<ListView> problems;
    NodeRef<LineEdit> filter;
    NodeRef<TreeView> tree;
    NodeRef<Button> monitor_button;
    NodeRef<Button> baud_button;
    NodeRef<Button> compile_button;
    NodeRef<Button> upload_button;
    NodeRef<Button> cancel_button;
    NodeRef<Button> quit_button;

    NodeRef<PanelContainer> help_overlay;
    NodeRef<Label> help_text;
    NodeRef<Label> help_footer;

    NodeRef<PanelContainer> settings_overlay;
    NodeRef<ListView> settings_list;
    NodeRef<Label> settings_footer;

    NodeRef<PanelContainer> search_overlay;
    NodeRef<LineEdit> search_query;
    NodeRef<ListView> search_results;
    NodeRef<Label> search_footer;

    NodeRef<PanelContainer> new_overlay;
    NodeRef<ListView> new_templates;
    NodeRef<LineEdit> new_name;
    NodeRef<Label> new_footer;

    NodeRef<PanelContainer> text_overlay;
    NodeRef<Label> text_title;
    NodeRef<LineEdit> text_edit;
    NodeRef<Label> text_footer;

    NodeRef<PanelContainer> confirm_overlay;
    NodeRef<Label> confirm_label;
    NodeRef<Label> confirm_footer;

    NodeRef<PanelContainer> actions_overlay;
    NodeRef<ListView> actions_list;
    NodeRef<Label> actions_footer;

    fs::path selected_path;
    std::deque<std::string> activity;
    bool activity_dirty = false;

    double refresh_accumulator = 0.0;
    std::string last_board_text;
    std::string last_job_text;
    std::string last_status_text;
    std::string last_monitor_error;
    std::uint64_t last_job_generation = 0;
    JobState last_job_state = JobState::Idle;
    bool resume_monitor_after_job = false;
    bool force_monitor_after_job = false;

    OverlayMode overlay = OverlayMode::None;
    TextPurpose text_purpose = TextPurpose::Rename;
    fs::path pending_path;

    std::string active_editor;
    std::vector<Diagnostic> diagnostics;
    bool problems_visible = false;
    BuildReport last_report;

    std::string settings_port;
    std::string settings_fqbn;
    int settings_baud_index = 0;
    std::vector<std::string> settings_port_options;
    std::vector<FqbnOption> settings_fqbn_options;

    std::vector<SearchHit> search_hits;
    std::vector<std::string> action_ids;
    std::vector<std::string> new_template_keys;

    std::chrono::steady_clock::time_point job_started_at;
    bool job_timer_running = false;
    std::chrono::steady_clock::time_point header_status_until;
    std::string header_status;
    const char* header_status_color = "BRIGHT_CYAN";

    static int nearest_baud_index(int baud) {
        int best = 0;
        int best_distance = -1;
        for (int index = 0; index < static_cast<int>(std::size(SERIAL_BAUDIOS)); ++index) {
            const int distance = std::abs(SERIAL_BAUDIOS[index] - baud);
            if (best_distance < 0 || distance < best_distance) {
                best = index;
                best_distance = distance;
            }
        }
        return best;
    }

    int current_baud() const { return SERIAL_BAUDIOS[baud_index]; }

    bool selected_is_file() const {
        return !selected_path.empty() && fs::is_regular_file(selected_path);
    }

    std::string selected_relative() const {
        if (selected_path.empty()) return "(sin seleccion)";
        return model->relative(selected_path);
    }

    // --- Activity log -------------------------------------------------------

    void log_line(const std::string& line) {
        activity.push_back("[" + timestamp() + "] " + line);
        while (static_cast<int>(activity.size()) > ACTIVITY_LINES) activity.pop_front();
        activity_dirty = true;
    }

    void flush_activity() {
        if (!activity_dirty) return;
        activity_dirty = false;

        std::string text;
        for (const std::string& line : activity) {
            if (!text.empty()) text += "\n";
            text += line;
        }

        if (auto* label = activity_label.get()) {
            label->set_text(text);
        }
        if (auto* view = activity_scroll.get()) {
            view->scroll_to_bottom();
        }
    }

    // --- Tree ---------------------------------------------------------------

    void rebuild_tree() {
        if (auto* view = tree.get()) {
            const std::vector<TreeRow>& rows = model->rows();

            std::vector<std::string> items;
            items.reserve(rows.size());
            for (const TreeRow& row : rows) {
                std::string marker;
                if (row.node->is_dir) {
                    marker = row.expanded ? "▾ " : "▸ ";
                } else {
                    marker = "  ";
                }
                items.push_back(row.prefix + marker + row.node->name);
            }

            view->set_items(std::move(items));
            for (int index = 0; index < static_cast<int>(rows.size()); ++index) {
                view->set_item_color(index, rows[index].node->is_dir
                                                ? Color::from_name("CYAN")
                                                : Color::from_name("WHITE"));
            }

            fs::path target = selected_path;
            while (!target.empty() && model->index_of(target) < 0
                   && target != root_path) {
                target = target.parent_path();
            }

            int index = model->index_of(target);
            if (index < 0 && !rows.empty()) {
                index = 0;
                target = rows[0].node->path;
            }

            if (index >= 0) {
                view->set_selected(index);
                selected_path = target;
            } else {
                view->set_selected(-1);
                selected_path.clear();
            }
        }

        update_status();
    }

    void rescan_tree() {
        model->rescan();
        rebuild_tree();
        log_line("[arbol] refrescado");
    }

    void on_tree_selection(int index) {
        const TreeRow* row = model->row_at(index);
        if (row == nullptr) return;
        selected_path = row->node->path;
        update_status();
    }

    void on_tree_activated(int index) {
        const TreeRow* row = model->row_at(index);
        if (row == nullptr) return;

        if (row->node->is_dir) {
            model->set_expanded(row->node->path, !row->expanded);
            rebuild_tree();
            return;
        }

        selected_path = row->node->path;
        update_status();
    }

    void expand_selected() {
        const TreeRow* row = model->row_at(tree.get() != nullptr ? tree->selected() : -1);
        if (row == nullptr || !row->node->is_dir) return;
        if (row->expanded) return;

        model->set_expanded(row->node->path, true);
        rebuild_tree();
    }

    void collapse_selected() {
        const TreeRow* row = model->row_at(tree.get() != nullptr ? tree->selected() : -1);
        if (row == nullptr) return;

        if (row->node->is_dir && row->expanded) {
            model->set_expanded(row->node->path, false);
            rebuild_tree();
            return;
        }

        const TreeNode* parent = row->node->parent;
        if (parent != nullptr && parent->path != root_path) {
            selected_path = parent->path;
            rebuild_tree();
        }
    }

    void on_filter_changed(const std::string& text) {
        model->set_filter(text);
        rebuild_tree();
    }

    void on_filter_submitted(const std::string&) {
        if (auto* view = tree.get()) view->grab_focus();
    }

    // --- Jobs ---------------------------------------------------------------

    void compile_selected() {
        if (!selected_is_file()) {
            log_line("[!] selecciona un archivo .ino o .cpp en el arbol");
            return;
        }
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso");
            return;
        }
        service->start_compile(selected_path);
    }

    void upload_selected() {
        upload_common(false);
    }

    void upload_and_monitor() {
        upload_common(true);
    }

    void upload_common(bool force_monitor) {
        if (!selected_is_file()) {
            log_line("[!] selecciona un archivo .ino o .cpp en el arbol");
            return;
        }
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso");
            return;
        }

        const std::string port = service->effective_port();
        if (port.empty()) {
            log_line("[!] no hay puerto: conecta el Arduino o pasa --port");
            return;
        }

        if (monitor.is_open()) {
            monitor.stop();
            resume_monitor_after_job = true;
            log_line("[monitor] cerrado para subir");
        } else {
            resume_monitor_after_job = false;
        }
        force_monitor_after_job = force_monitor;

        service->start_upload(selected_path, port);
    }

    void cancel_job() {
        if (!service->busy()) return;
        service->cancel();
        log_line("[..] cancelando...");
    }

    void quit() {
        monitor.stop();
        SceneManager::get_instance().stop_running();
    }

    // --- Monitor ------------------------------------------------------------

    void start_monitor() {
        if (monitor.is_open()) return;

        const std::string port = service->effective_port();
        if (port.empty()) {
            log_line("[!] no hay puerto para el monitor");
            return;
        }

        std::string error;
        if (!monitor.start(port, current_baud(), &error)) {
            log_line("[!] " + error);
            last_monitor_error = monitor.last_error();
            return;
        }

        log_line("[monitor] " + port + " a " + std::to_string(current_baud())
                 + " baudios (la placa se reinicia al abrir)");
    }

    void toggle_monitor() {
        if (monitor.is_open()) {
            monitor.stop();
            log_line("[monitor] cerrado");
        } else {
            start_monitor();
        }
    }

    void cycle_baud() {
        baud_index = (baud_index + 1) % static_cast<int>(std::size(SERIAL_BAUDIOS));

        if (monitor.is_open()) {
            monitor.stop();
            start_monitor();
        }
        update_status();
    }

    void drain_serial() {
        const std::deque<std::string> lines = monitor.take_lines();
        for (const std::string& line : lines) log_line("  " + line);

        if (!monitor.is_open()) {
            const std::string error = monitor.last_error();
            if (!error.empty() && error != last_monitor_error) {
                log_line("[!] monitor: " + error);
                last_monitor_error = error;
            }
        }
    }

    // --- Overlays -----------------------------------------------------------

    bool selected_is_dir() const {
        if (selected_path.empty()) return false;
        std::error_code code;
        return fs::is_directory(selected_path, code) && !code;
    }

    bool is_within_root(const fs::path& path) const {
        std::error_code code;
        const fs::path relative = fs::relative(path, root_path, code);
        return !code && !relative.empty() && relative.string().rfind("..", 0) != 0;
    }

    std::string relative_display(const fs::path& path) const {
        std::error_code code;
        const fs::path relative = fs::relative(path, root_path, code);
        if (!code && !relative.empty() && relative.string().rfind("..", 0) != 0) {
            return relative.string();
        }
        return path.string();
    }

    void select_in_tree(const fs::path& path) {
        if (auto* edit = filter.get()) edit->set_text("");
        model->set_filter("");
        model->rescan();
        model->expand_to(path);
        selected_path = path;
        rebuild_tree();

        if (auto* view = tree.get()) {
            const int index = model->index_of(path);
            if (index >= 0) {
                view->set_selected(index);
                view->grab_focus();
            }
        }
        update_status();
    }

    void set_overlay_panels_visible(OverlayMode mode) {
        if (auto* panel = help_overlay.get()) panel->set_visible(mode == OverlayMode::Help);
        if (auto* panel = settings_overlay.get()) {
            panel->set_visible(mode == OverlayMode::Settings);
        }
        if (auto* panel = search_overlay.get()) {
            panel->set_visible(mode == OverlayMode::Search);
        }
        if (auto* panel = new_overlay.get()) {
            panel->set_visible(mode == OverlayMode::NewSketch);
        }
        if (auto* panel = text_overlay.get()) panel->set_visible(mode == OverlayMode::Text);
        if (auto* panel = confirm_overlay.get()) {
            panel->set_visible(mode == OverlayMode::ConfirmDelete);
        }
        if (auto* panel = actions_overlay.get()) {
            panel->set_visible(mode == OverlayMode::Actions);
        }
    }

    void begin_overlay(OverlayMode mode) {
        overlay = mode;
        if (auto* panel = background.get()) panel->set_visible(false);
        set_overlay_panels_visible(mode);
        update_status();
    }

    void close_overlay() {
        overlay = OverlayMode::None;
        set_overlay_panels_visible(OverlayMode::None);
        if (auto* panel = background.get()) panel->set_visible(true);
        if (problems_visible && problems.get() != nullptr) {
            problems->grab_focus();
        } else if (auto* view = tree.get()) {
            view->grab_focus();
        }
        update_status();
    }

    void open_help() {
        if (auto* label = help_text.get()) {
            label->set_text(
                "ARBOL\n"
                "- flechas      mover el cursor\n"
                "- Enter        abrir/cerrar carpeta o elegir archivo\n"
                "- /            filtrar por nombre\n"
                "- r            refrescar el arbol\n"
                "\n"
                "EDITAR Y COMPILAR\n"
                "- e            abrir el archivo en el editor externo\n"
                "- c            compilar\n"
                "- u            compilar y subir\n"
                "- s            compilar, subir y abrir el monitor\n"
                "- p            ver ACTIVIDAD o PROBLEMAS\n"
                "- Enter        en PROBLEMAS: abrir en la linea del error\n"
                "\n"
                "ARCHIVOS\n"
                "- n            nuevo sketch desde plantilla\n"
                "- a            acciones: duplicar, renombrar, borrar...\n"
                "- g            buscar texto en todos los archivos\n"
                "\n"
                "MONITOR Y PLACA\n"
                "- m            abrir/cerrar el monitor serie\n"
                "- F2           puerto, placa, baudios, guardar config\n"
                "- Tab          cambiar el foco\n"
                "\n"
                "SALIR\n"
                "- q            salir de la TUI");
        }
        if (auto* label = help_footer.get()) {
            label->set_text("? o Esc para volver");
            label->set_text_color("BRIGHT_BLACK");
        }
        begin_overlay(OverlayMode::Help);
    }

    void handle_overlay_key(const InputEvent& event) {
        if (event.key == Key::TAB) {
            if (event.shift) {
                FocusManager::get_instance().focus_prev();
            } else {
                FocusManager::get_instance().focus_next();
            }
            return;
        }

        if (event.key == Key::ESCAPE || event.key == Key::Q) {
            if (overlay == OverlayMode::Text && text_purpose == TextPurpose::CustomFqbn) {
                show_settings_screen();
                return;
            }
            close_overlay();
            return;
        }

        switch (overlay) {
            case OverlayMode::Help:
                close_overlay();
                break;

            case OverlayMode::ConfirmDelete:
                if (event.text == U'y' || event.text == U'Y') {
                    confirm_delete();
                } else if (event.text == U'n' || event.text == U'N') {
                    close_overlay();
                }
                break;

            case OverlayMode::Settings:
                if (event.key == Key::LEFT) {
                    settings_cycle(-1);
                } else if (event.key == Key::RIGHT) {
                    settings_cycle(1);
                }
                break;

            case OverlayMode::Text:
                break;

            case OverlayMode::Actions:
            case OverlayMode::Search:
            case OverlayMode::NewSketch:
            case OverlayMode::None:
                break;
        }
    }

    // --- Settings -----------------------------------------------------------

    void build_settings_options() {
        settings_port_options.clear();
        settings_port_options.push_back("auto");

        const BoardInfo board = state->board_snapshot();
        for (const DetectedPort& port : board.ports) {
            append_unique(settings_port_options, port.address);
        }
        if (settings_port != "auto") append_unique(settings_port_options, settings_port);

        settings_fqbn_options = known_fqbns();
        if (!board.matching_fqbn.empty()) {
            const bool already = std::any_of(
                settings_fqbn_options.begin(), settings_fqbn_options.end(),
                [&](const FqbnOption& option) { return option.fqbn == board.matching_fqbn; });
            if (!already) {
                const std::string label = board.matching_board.empty()
                    ? board.matching_fqbn
                    : board.matching_board;
                settings_fqbn_options.push_back({label, board.matching_fqbn});
            }
        }

        const bool known = std::any_of(
            settings_fqbn_options.begin(), settings_fqbn_options.end(),
            [&](const FqbnOption& option) { return option.fqbn == settings_fqbn; });
        if (!known) settings_fqbn_options.push_back({"Personalizado", settings_fqbn});

        const int baud_count = static_cast<int>(std::size(SERIAL_BAUDIOS));
        settings_baud_index = std::clamp(settings_baud_index, 0, baud_count - 1);
    }

    std::string port_label(const std::string& port) const {
        if (port == "auto") {
            const BoardInfo board = state->board_snapshot();
            if (!board.port.empty()) return "auto (" + board.port + ")";
            return "auto (sin puerto detectado)";
        }
        return port;
    }

    std::string fqbn_label(const std::string& fqbn) const {
        for (const FqbnOption& option : settings_fqbn_options) {
            if (option.fqbn == fqbn) return option.label + "  [" + option.fqbn + "]";
        }
        return fqbn;
    }

    void rebuild_settings_items(int select_row) {
        std::vector<std::string> items;
        items.push_back("Puerto   : " + port_label(settings_port));
        items.push_back("Placa    : " + fqbn_label(settings_fqbn));
        items.push_back("Baudios  : "
                        + std::to_string(SERIAL_BAUDIOS[settings_baud_index]));
        items.push_back("FQBN personalizado...");
        items.push_back("Guardar y aplicar");

        if (auto* list = settings_list.get()) {
            list->set_items(std::move(items));
            if (select_row >= 0) list->set_selected(select_row);
        }
    }

    void show_settings_screen() {
        begin_overlay(OverlayMode::Settings);
        rebuild_settings_items(0);
        if (auto* list = settings_list.get()) list->grab_focus();
        if (auto* label = settings_footer.get()) {
            label->set_text("up/down fila   left/right cambiar   Enter elegir   Esc cancelar");
            label->set_text_color("BRIGHT_BLACK");
        }
    }

    void open_settings() {
        settings_port = config.port;
        settings_fqbn = config.fqbn;
        settings_baud_index = baud_index;
        build_settings_options();
        show_settings_screen();
    }

    void settings_cycle(int delta) {
        if (delta == 0 || settings_list.get() == nullptr) return;
        const int row = settings_list->selected();

        if (row == 0) {
            const int count = static_cast<int>(settings_port_options.size());
            if (count == 0) return;
            int index = 0;
            for (int i = 0; i < count; ++i) {
                if (settings_port_options[static_cast<std::size_t>(i)] == settings_port) {
                    index = i;
                    break;
                }
            }
            index = (index + delta + count) % count;
            settings_port = settings_port_options[static_cast<std::size_t>(index)];
        } else if (row == 1) {
            const int count = static_cast<int>(settings_fqbn_options.size());
            if (count == 0) return;
            int index = 0;
            for (int i = 0; i < count; ++i) {
                if (settings_fqbn_options[static_cast<std::size_t>(i)].fqbn == settings_fqbn) {
                    index = i;
                    break;
                }
            }
            index = (index + delta + count) % count;
            settings_fqbn = settings_fqbn_options[static_cast<std::size_t>(index)].fqbn;
        } else if (row == 2) {
            const int count = static_cast<int>(std::size(SERIAL_BAUDIOS));
            settings_baud_index = (settings_baud_index + delta + count) % count;
        } else {
            return;
        }

        rebuild_settings_items(row);
    }

    void on_settings_activated(int index) {
        if (index == 3) {
            open_text_overlay(TextPurpose::CustomFqbn, "FQBN PERSONALIZADO",
                              settings_fqbn);
            return;
        }
        if (index == 4) {
            apply_settings();
            return;
        }
        settings_cycle(1);
    }

    void apply_settings() {
        if (service->busy()) {
            log_line("[!] espera a que termine el trabajo en curso");
            if (auto* label = settings_footer.get()) {
                label->set_text("hay un trabajo en curso; cancela o espera");
                label->set_text_color("BRIGHT_RED");
            }
            return;
        }

        const std::string old_port = config.port;
        const int old_baud = config.baud;

        config.port = settings_port;
        config.fqbn = settings_fqbn;
        config.baud = SERIAL_BAUDIOS[settings_baud_index];
        baud_index = settings_baud_index;

        service->set_port(config.port);
        service->set_fqbn(config.fqbn);

        if (monitor.is_open() && (old_port != config.port || old_baud != config.baud)) {
            monitor.stop();
            log_line("[monitor] reiniciando con la nueva configuracion");
            start_monitor();
        }

        std::string error;
        const std::string path = config.config_path.empty() ? default_config_path()
                                                            : config.config_path;
        if (save_config(path, config, &error)) {
            log_line("[config] guardado en " + path);
        } else {
            log_line("[!] " + error);
        }

        log_line("[config] puerto=" + config.port + "  fqbn=" + config.fqbn
                 + "  baud=" + std::to_string(config.baud));
        close_overlay();
        service->rescan_now();
        last_status_text.clear();
        update_status();
    }

    // --- Search -------------------------------------------------------------

    void open_search() {
        search_hits.clear();
        if (auto* edit = search_query.get()) {
            edit->set_text("");
        }
        if (auto* list = search_results.get()) {
            list->set_items({});
        }
        if (auto* label = search_footer.get()) {
            label->set_text("escribe y pulsa Enter; Esc cierra");
            label->set_text_color("BRIGHT_BLACK");
        }
        begin_overlay(OverlayMode::Search);
        if (auto* edit = search_query.get()) edit->grab_focus();
    }

    void on_search_submitted(const std::string& query) {
        search_hits = search_text(root_path, query);

        std::vector<std::string> items;
        items.reserve(search_hits.size());
        for (const SearchHit& hit : search_hits) {
            items.push_back(relative_display(hit.file) + ":" + std::to_string(hit.line)
                            + "  " + shorten_text(hit.preview, 100));
        }

        if (auto* list = search_results.get()) {
            list->set_items(std::move(items));
            if (!search_hits.empty()) list->set_selected(0);
        }
        if (auto* label = search_footer.get()) {
            if (query.empty()) {
                label->set_text("escribe y pulsa Enter; Esc cierra");
            } else if (search_hits.empty()) {
                label->set_text("sin resultados para \"" + query + "\"");
            } else {
                label->set_text(std::to_string(search_hits.size())
                                + " resultados   Enter abre   Esc cierra");
            }
            label->set_text_color("BRIGHT_BLACK");
        }

        if (!search_hits.empty()) {
            if (auto* list = search_results.get()) list->grab_focus();
        }
    }

    void on_search_activated(int index) {
        if (index < 0 || index >= static_cast<int>(search_hits.size())) return;
        const SearchHit hit = search_hits[static_cast<std::size_t>(index)];
        close_overlay();
        if (fs::exists(hit.file)) {
            select_in_tree(hit.file);
        }
        open_in_editor(hit.file, hit.line);
    }

    // --- New sketch ---------------------------------------------------------

    void open_new_sketch() {
        new_template_keys = {"blink", "serial", "empty"};
        if (auto* edit = new_name.get()) {
            edit->set_text("Blink");
            edit->set_caret(edit->get_text().size());
        }
        if (auto* label = new_footer.get()) {
            label->set_text("Enter en la plantilla y luego en el nombre; Esc cancela");
            label->set_text_color("BRIGHT_BLACK");
        }
        begin_overlay(OverlayMode::NewSketch);
        if (auto* list = new_templates.get()) {
            list->set_items({
                "Blink   - parpadea el LED integrado",
                "Serie   - imprime millis() en el monitor",
                "Vacio   - setup() y loop() vacios",
            });
            list->set_selected(0);
            list->grab_focus();
        }
    }

    void on_template_activated(int index) {
        if (index < 0 || index >= static_cast<int>(new_template_keys.size())) return;
        const char* defaults[] = {"Blink", "Serie", "Sketch"};
        if (auto* edit = new_name.get()) {
            edit->set_text(defaults[index]);
            edit->set_caret(edit->get_text().size());
            edit->grab_focus();
        }
    }

    void on_new_name_submitted(const std::string& text) {
        const int index = new_templates.get() != nullptr ? new_templates->selected() : 0;
        const std::string key =
            (index >= 0 && index < static_cast<int>(new_template_keys.size()))
            ? new_template_keys[static_cast<std::size_t>(index)]
            : "empty";

        fs::path parent = root_path;
        if (selected_is_dir()) {
            parent = selected_path;
        } else if (!selected_path.empty()) {
            parent = selected_path.parent_path();
        }

        const FileActionResult result = create_sketch(parent, text, key);
        if (!result.ok) {
            log_line("[!] " + result.error);
            if (auto* label = new_footer.get()) {
                label->set_text(result.error);
                label->set_text_color("BRIGHT_RED");
            }
            return;
        }

        log_line("[archivo] creado " + relative_display(result.path));
        close_overlay();
        select_in_tree(result.path);
    }

    // --- Text input (rename, duplicate, custom FQBN) -------------------------

    void open_text_overlay(TextPurpose purpose, const std::string& title,
                           const std::string& initial) {
        text_purpose = purpose;
        text_title->set_text(title);
        text_edit->set_text(initial);
        text_edit->set_caret(text_edit->get_text().size());
        if (auto* label = text_footer.get()) {
            label->set_text("Enter confirma   Esc cancela");
            label->set_text_color("BRIGHT_BLACK");
        }
        begin_overlay(OverlayMode::Text);
        text_edit->grab_focus();
    }

    void begin_rename() {
        if (selected_path.empty()) {
            log_line("[!] selecciona un archivo o carpeta");
            return;
        }
        const fs::path folder = sketch_folder_for(selected_path);
        const fs::path base = folder.empty() ? selected_path : folder;
        const std::string initial = folder.empty() ? base.stem().string()
                                                   : base.filename().string();
        pending_path = selected_path;
        open_text_overlay(TextPurpose::Rename, "RENOMBRAR", initial);
    }

    void begin_duplicate() {
        if (selected_path.empty()) {
            log_line("[!] selecciona un archivo o carpeta");
            return;
        }
        pending_path = selected_path;
        open_text_overlay(TextPurpose::Duplicate, "DUPLICAR",
                          suggest_copy_name(selected_path));
    }

    void on_text_submitted(const std::string& text) {
        if (text_purpose == TextPurpose::CustomFqbn) {
            const std::string value = trim_copy(text);
            if (value.find(':') == std::string::npos || value.find(' ') != std::string::npos) {
                if (auto* label = text_footer.get()) {
                    label->set_text("FQBN invalido: usa proveedor:arquitectura:placa");
                    label->set_text_color("BRIGHT_RED");
                }
                return;
            }
            settings_fqbn = value;
            show_settings_screen();
            return;
        }

        FileActionResult result;
        if (text_purpose == TextPurpose::Rename) {
            result = rename_path(pending_path, text);
        } else {
            result = duplicate_path(pending_path, text);
        }

        if (!result.ok) {
            log_line("[!] " + result.error);
            if (auto* label = text_footer.get()) {
                label->set_text(result.error);
                label->set_text_color("BRIGHT_RED");
            }
            return;
        }

        log_line("[archivo] " + std::string(text_purpose == TextPurpose::Rename
                                                ? "renombrado a "
                                                : "duplicado como ")
                 + relative_display(result.path));
        close_overlay();
        select_in_tree(result.path);
    }

    // --- Delete -------------------------------------------------------------

    void begin_delete() {
        if (selected_path.empty()) {
            log_line("[!] selecciona un archivo o carpeta");
            return;
        }
        pending_path = selected_path;
        if (auto* label = confirm_label.get()) {
            label->set_text("Borrar " + relative_display(pending_path) + " ?\n\n"
                            + pending_path.string());
        }
        if (auto* label = confirm_footer.get()) {
            label->set_text("y confirma   n o Esc cancela");
            label->set_text_color("BRIGHT_YELLOW");
        }
        begin_overlay(OverlayMode::ConfirmDelete);
    }

    void confirm_delete() {
        const fs::path target = pending_path;
        const fs::path parent = target.parent_path();
        const FileActionResult result = remove_path(target, root_path);

        if (!result.ok) {
            log_line("[!] " + result.error);
            close_overlay();
            return;
        }

        log_line("[archivo] borrado " + relative_display(target));
        close_overlay();
        rescan_tree();
        select_in_tree(parent);
    }

    // --- Actions menu -------------------------------------------------------

    void open_actions() {
        std::vector<std::string> items;
        action_ids.clear();

        auto add = [&](const std::string& id, const std::string& label) {
            action_ids.push_back(id);
            items.push_back(label);
        };

        if (!selected_path.empty() && fs::is_regular_file(selected_path)) {
            add("edit", "Editar en el editor");
        }
        add("new", "Nuevo sketch");
        if (!selected_path.empty()) {
            add("duplicate", "Duplicar");
            add("rename", "Renombrar");
            add("delete", "Borrar");
        }
        add("search", "Buscar en los archivos");

        if (auto* label = actions_footer.get()) {
            label->set_text("Enter ejecuta   Esc cancela");
            label->set_text_color("BRIGHT_BLACK");
        }
        begin_overlay(OverlayMode::Actions);
        if (auto* list = actions_list.get()) {
            list->set_items(std::move(items));
            list->set_selected(0);
            list->grab_focus();
        }
    }

    void on_action_activated(int index) {
        if (index < 0 || index >= static_cast<int>(action_ids.size())) return;
        const std::string action = action_ids[static_cast<std::size_t>(index)];
        close_overlay();

        if (action == "edit") edit_selected();
        else if (action == "new") open_new_sketch();
        else if (action == "duplicate") begin_duplicate();
        else if (action == "rename") begin_rename();
        else if (action == "delete") begin_delete();
        else if (action == "search") open_search();
    }

    // --- Problems -----------------------------------------------------------

    void update_activity_title() {
        if (auto* label = activity_title.get()) {
            if (problems_visible) {
                const int errors = last_report.error_count();
                const int warnings = last_report.warning_count();
                label->set_text("PROBLEMAS  " + std::to_string(errors) + " errores, "
                                + std::to_string(warnings) + " avisos  · p actividad");
                label->set_text_color("BRIGHT_RED");
            } else {
                std::string text = "ACTIVIDAD";
                if (!diagnostics.empty()) {
                    text += " · p problemas (" + std::to_string(diagnostics.size())
                        + ")";
                }
                label->set_text(text);
                label->set_text_color("BRIGHT_YELLOW");
            }
        }
    }

    void set_problems_visible(bool visible) {
        const bool had_problem_focus = problems.get() != nullptr
            && problems->is_focused();
        problems_visible = visible && !diagnostics.empty();
        if (auto* view = activity_scroll.get()) view->set_visible(!problems_visible);
        if (auto* list = problems.get()) list->set_visible(problems_visible);
        update_activity_title();

        if (!problems_visible && had_problem_focus) {
            if (auto* view = tree.get()) view->grab_focus();
        }
    }

    void toggle_problems() {
        if (problems_visible) {
            set_problems_visible(false);
            if (auto* view = tree.get()) view->grab_focus();
            return;
        }
        if (diagnostics.empty()) {
            log_line("[info] no hay problemas todavia");
            return;
        }
        set_problems_visible(true);
        if (auto* list = problems.get()) list->grab_focus();
    }

    void rebuild_problem_items() {
        std::vector<std::string> items;
        items.reserve(diagnostics.size());
        for (const Diagnostic& item : diagnostics) {
            const char* icon = item.severity == DiagnosticSeverity::Error
                ? "✖ "
                : (item.severity == DiagnosticSeverity::Warning ? "! " : "· ");
            items.push_back(std::string(icon) + relative_display(item.file) + ":"
                            + std::to_string(item.line) + "  " + item.message);
        }

        if (auto* list = problems.get()) {
            list->set_items(std::move(items));
            if (!diagnostics.empty() && list->selected() < 0) list->set_selected(0);
            for (int index = 0; index < static_cast<int>(diagnostics.size()); ++index) {
                const Diagnostic& item = diagnostics[static_cast<std::size_t>(index)];
                list->set_item_color(
                    index, Color::from_name(item.severity == DiagnosticSeverity::Error
                                                ? "BRIGHT_RED"
                                                : (item.severity == DiagnosticSeverity::Warning
                                                       ? "BRIGHT_YELLOW"
                                                       : "BRIGHT_BLACK")));
            }
        }
    }

    void on_problem_activated(int index) {
        if (index < 0 || index >= static_cast<int>(diagnostics.size())) return;
        const Diagnostic item = diagnostics[static_cast<std::size_t>(index)];

        if (fs::exists(item.file)) {
            std::error_code code;
            if (fs::is_regular_file(item.file, code) && !code) {
                if (is_within_root(item.file)) select_in_tree(item.file);
                open_in_editor(item.file, item.line);
                return;
            }
        }

        log_line("[!] no encuentro " + item.file.string());
    }

    void update_memory_labels(const MemoryUse& memory) {
        if (!memory.known || memory.flash_used < 0) {
            if (auto* label = flash_label.get()) label->set_visible(false);
            if (auto* label = ram_label.get()) label->set_visible(false);
            return;
        }

        if (auto* label = flash_label.get()) {
            std::ostringstream text;
            text << "FLASH  [" << usage_bar(memory.flash_used, memory.flash_max) << "]  "
                 << memory.flash_used << "/" << memory.flash_max << " B";
            if (memory.flash_max > 0) {
                text << "  "
                     << static_cast<int>(100.0 * memory.flash_used / memory.flash_max + 0.5)
                     << "%";
            }
            label->set_text(text.str());
            label->set_text_color(memory_color(memory.flash_used, memory.flash_max));
            label->set_visible(true);
        }

        if (memory.ram_used >= 0) {
            if (auto* label = ram_label.get()) {
                std::ostringstream text;
                text << "RAM    [" << usage_bar(memory.ram_used, memory.ram_max) << "]  "
                     << memory.ram_used << "/" << memory.ram_max << " B";
                if (memory.ram_max > 0) {
                    text << "  "
                         << static_cast<int>(100.0 * memory.ram_used / memory.ram_max + 0.5)
                         << "%";
                }
                label->set_text(text.str());
                label->set_text_color(memory_color(memory.ram_used, memory.ram_max));
                label->set_visible(true);
            }
        } else if (auto* label = ram_label.get()) {
            label->set_visible(false);
        }
    }

    void apply_build_report(const JobInfo& job) {
        last_report = parse_build_output(job.log, job.prepared_dir, job.source_path);
        diagnostics = last_report.diagnostics;
        rebuild_problem_items();
        update_memory_labels(last_report.memory);

        if (job.state == JobState::Failed && !diagnostics.empty()) {
            set_problems_visible(true);
            if (auto* list = problems.get()) list->grab_focus();
        } else {
            set_problems_visible(false);
        }
        update_activity_title();
    }

    // --- Editor -------------------------------------------------------------

    void open_in_editor(const fs::path& path, int line) {
        std::error_code code;
        if (!fs::is_regular_file(path, code) || code) {
            log_line("[!] no es un archivo: " + path.string());
            return;
        }

        const EditorCommand command = build_editor_command(config.editor, path, line);
        if (!command.ok()) {
            log_line("[!] " + command.error);
            return;
        }

        log_line("[editor] " + path.filename().string()
                 + (line > 0 ? ":" + std::to_string(line) : ""));

        SceneManager::get_instance().suspend_terminal();
        const EditorRunResult result = run_in_terminal(command.argv);
        SceneManager::get_instance().resume_terminal();

        if (!result.error.empty()) log_line("[!] " + result.error);
        else if (result.exit_code != 0) {
            log_line("[!] el editor termino con codigo "
                     + std::to_string(result.exit_code));
        }

        const fs::path target = selected_path;
        model->rescan();
        selected_path = target;
        rebuild_tree();
        update_status();
    }

    void edit_selected() {
        if (!selected_is_file()) {
            log_line("[!] selecciona un archivo .ino o .cpp");
            return;
        }
        open_in_editor(selected_path, 0);
    }

    // --- Shared state -------------------------------------------------------

    std::string board_text(const BoardInfo& board) const {
        std::ostringstream out;

        if (!board.present) {
            out << "Sin placa detectada\n";
            if (!board.scan_error.empty()) out << board.scan_error << "\n";
            else out << "Revisa el cable USB y el grupo dialout\n";
            out << "FQBN objetivo: " << config.fqbn;
            return out.str();
        }

        out << "Puerto : " << board.port;
        if (!board.protocol_label.empty()) out << "   " << board.protocol_label;
        out << "\n";

        out << "USB    : VID " << (board.vid.empty() ? "?" : board.vid)
            << "  PID " << (board.pid.empty() ? "?" : board.pid)
            << "  SN " << (board.serial.empty() ? "?" : board.serial) << "\n";

        if (!board.matching_board.empty()) {
            out << "Placa  : " << board.matching_board;
            if (!board.matching_fqbn.empty()) out << "  (" << board.matching_fqbn << ")";
            out << "\n";
        } else {
            out << "Placa  : no identificada por arduino-cli\n";
        }

        out << "FQBN   : " << config.fqbn << "\n";
        out << "Acceso : "
            << ((board.can_read && board.can_write) ? "OK"
                                                    : "sin permiso (grupo dialout)");
        if (!board.scan_error.empty()) out << "\n" << board.scan_error;
        return out.str();
    }

    std::string elapsed_text() const {
        if (!job_timer_running) return {};
        const double seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - job_started_at).count();
        std::ostringstream out;
        out << std::fixed << std::setprecision(1) << seconds << " s";
        return out.str();
    }

    std::string format_seconds(double seconds) const {
        std::ostringstream out;
        out << std::fixed << std::setprecision(1) << seconds;
        return out.str();
    }

    void refresh_header() {
        if (auto* label = header.get()) {
            std::string text = "Guayaba Arduino TUI  -  " + shorten(root_path.string(), 96);
            if (!header_status.empty()) text = header_status + "   " + text;
            label->set_text(text);
            label->set_text_color(header_status_color);
        }
    }

    void set_header_status(const std::string& status, const char* color) {
        header_status = status;
        header_status_color = color;
        header_status_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        refresh_header();
    }

    void update_header_status_expiry() {
        if (header_status.empty()) return;
        if (std::chrono::steady_clock::now() < header_status_until) return;
        header_status.clear();
        header_status_color = "BRIGHT_CYAN";
        refresh_header();
    }

    void refresh_from_shared() {
        const BoardInfo board = state->board_snapshot();
        const std::string board_info = board_text(board);
        if (board_info != last_board_text) {
            if (auto* label = board_label.get()) label->set_text(board_info);
            last_board_text = board_info;
        }

        const JobInfo job = state->job_snapshot();

        if (job.generation != last_job_generation) {
            last_job_generation = job.generation;

            if (job.state != last_job_state) {
                const bool finished = job.state == JobState::Success
                    || job.state == JobState::Failed
                    || job.state == JobState::Cancelled;

                if (job.state == JobState::Running) {
                    job_started_at = std::chrono::steady_clock::now();
                    job_timer_running = true;
                    diagnostics.clear();
                    last_report = BuildReport{};
                    rebuild_problem_items();
                    update_memory_labels(MemoryUse{});
                    set_problems_visible(false);
                    update_activity_title();
                    header_status.clear();
                    header_status_color = "BRIGHT_CYAN";
                    refresh_header();
                    log_line("[..] " + job.message);
                } else if (finished) {
                    double seconds = 0.0;
                    if (job_timer_running) {
                        seconds = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - job_started_at).count();
                    }
                    job_timer_running = false;

                    const std::string suffix = job.state == JobState::Running
                        ? std::string()
                        : " en " + format_seconds(seconds) + " s";

                    switch (job.state) {
                        case JobState::Success:
                            log_line("[ok] " + job.message + suffix);
                            set_header_status("✓ ok", "BRIGHT_GREEN");
                            break;
                        case JobState::Failed:
                            log_line("[error] " + job.message + suffix);
                            if (config.bell != "off") {
                                std::cout << '\a' << std::flush;
                            }
                            set_header_status("✖ error", "BRIGHT_RED");
                            break;
                        case JobState::Cancelled:
                            log_line("[x] " + job.message + suffix);
                            set_header_status("cancelado", "BRIGHT_YELLOW");
                            break;
                        case JobState::Running:
                        case JobState::Idle:
                            break;
                    }

                    apply_build_report(job);

                    const bool reopen = resume_monitor_after_job
                        || (force_monitor_after_job && job.state == JobState::Success);
                    if (reopen) start_monitor();
                    resume_monitor_after_job = false;
                    force_monitor_after_job = false;
                }

                last_job_state = job.state;
            }
        }

        const std::string log = tail_lines(job.log, 6);
        const std::string shown = log.empty() ? "Sin actividad. c compila, u sube."
                                              : log;
        if (shown != last_job_text) {
            if (auto* label = job_label.get()) {
                label->set_text(shown);
                label->set_text_color(job.state == JobState::Failed ? "BRIGHT_RED"
                                                                    : "WHITE");
            }
            last_job_text = shown;
        }

        const bool busy = service->busy();
        if (auto* button = compile_button.get()) button->set_disabled(busy);
        if (auto* button = upload_button.get()) button->set_disabled(busy);
        if (auto* button = cancel_button.get()) button->set_disabled(!busy);

        if (auto* button = monitor_button.get()) {
            button->set_text(monitor.is_open() ? "Cerrar monitor" : "Abrir monitor");
        }
        if (auto* button = baud_button.get()) {
            button->set_text("Baud: " + std::to_string(current_baud()));
        }
    }

    void update_status() {
        std::string job = "listo";
        const JobInfo snapshot = state->job_snapshot();
        switch (snapshot.state) {
            case JobState::Running: {
                static const char* spinner[] = {"|", "/", "-", "\\"};
                const double seconds = job_timer_running
                    ? std::chrono::duration<double>(
                          std::chrono::steady_clock::now() - job_started_at).count()
                    : 0.0;
                const int frame = static_cast<int>(seconds * 4.0) % 4;
                job = std::string(spinner[frame]) + " " + snapshot.message + " "
                    + elapsed_text();
                break;
            }
            case JobState::Success: job = "ok"; break;
            case JobState::Failed: job = "error"; break;
            case JobState::Cancelled: job = "cancelado"; break;
            case JobState::Idle: job = "listo"; break;
        }

        std::string text = job + "  |  " + selected_relative() + "  |  ? ayuda";

        if (text != last_status_text) {
            if (auto* label = status_label.get()) label->set_text(text);
            last_status_text = text;
        }
    }
};

std::unique_ptr<Node> build_scene(std::shared_ptr<SharedState> state, const Config& config,
                                 const fs::path& root) {
    auto scene = std::make_unique<Node>("root");

    NodeRef<PanelContainer> background = scene->add_child<PanelContainer>("bg", Vec2{0, 0});
    background->set_anchor_preset(AnchorPreset::FullRect);
    background->get_stylebox().set_background_color("BLACK");
    background->get_stylebox().set_content_margin(1, 0, 1, 0);

    NodeRef<VBox> main = background->add_child<VBox>("main", Vec2{0, 0});
    main->set_anchor_preset(AnchorPreset::FullRect);
    main->set_separation(1);
    main->set_content_alignment(ContentAlignment::Begin);

    NodeRef<Label> header = main->add_child<Label>("header", Vec2{0, 0});
    header->set_custom_minimum_size({0, 1});
    header->set_clip_children(true);
    header->set_anchor_left(0.0f);
    header->set_anchor_right(1.0f);
    header->set_grow_x(Grow::Both);
    header->set_text_color("BRIGHT_CYAN");

    NodeRef<SplitContainer> split = main->add_child<SplitContainer>("split", Vec2{0, 0});
    split->set_anchor_preset(AnchorPreset::FullRect);
    split->set_orientation(SplitOrientation::VerticalDivider);
    split->set_min_first(30);
    split->set_min_second(45);
    split->set_divider_width(1);
    split->set_split_ratio(0.38f);
    split->get_divider_stylebox().set_background_color("BRIGHT_BLACK");

    // Left: the directory tree and its filter.
    NodeRef<PanelContainer> left = split->add_child<PanelContainer>("left", Vec2{0, 0});
    left->set_anchor_preset(AnchorPreset::FullRect);
    style_panel(*left.get());

    NodeRef<VBox> left_column = left->add_child<VBox>("leftbox", Vec2{0, 0});
    left_column->set_anchor_preset(AnchorPreset::FullRect);
    left_column->set_separation(0);
    left_column->set_content_alignment(ContentAlignment::Begin);

    NodeRef<Label> sketches_title = left_column->add_child<Label>("title", Vec2{0, 0});
    sketches_title->set_fit_content(true);
    sketches_title->set_anchor_left(0.0f);
    sketches_title->set_anchor_right(1.0f);
    sketches_title->set_grow_x(Grow::Both);
    sketches_title->set_text("SKETCHES");
    sketches_title->set_text_color("BRIGHT_YELLOW");

    NodeRef<LineEdit> filter = left_column->add_child<LineEdit>("filter", Vec2{0, 0});
    filter->set_anchor_left(0.0f);
    filter->set_anchor_right(1.0f);
    filter->set_grow_x(Grow::Both);
    style_line_edit(*filter.get());

    NodeRef<TreeView> tree = left_column->add_child<TreeView>("tree", Vec2{0, 0});
    tree->set_anchor_preset(AnchorPreset::FullRect);
    style_list(*tree.get());

    // Right: board information, monitor, job log and actions.
    NodeRef<PanelContainer> right = split->add_child<PanelContainer>("right", Vec2{0, 0});
    right->set_anchor_preset(AnchorPreset::FullRect);
    style_panel(*right.get());

    NodeRef<VBox> right_column = right->add_child<VBox>("rightbox", Vec2{0, 0});
    right_column->set_anchor_preset(AnchorPreset::FullRect);
    right_column->set_separation(1);
    right_column->set_content_alignment(ContentAlignment::Begin);

    NodeRef<Label> arduino_title = right_column->add_child<Label>("arduino_title", Vec2{0, 0});
    arduino_title->set_fit_content(true);
    arduino_title->set_anchor_left(0.0f);
    arduino_title->set_anchor_right(1.0f);
    arduino_title->set_grow_x(Grow::Both);
    arduino_title->set_text("ARDUINO");
    arduino_title->set_text_color("BRIGHT_YELLOW");

    NodeRef<Label> board = right_column->add_child<Label>("board", Vec2{0, 0});
    board->set_fit_content(true);
    board->set_anchor_left(0.0f);
    board->set_anchor_right(1.0f);
    board->set_grow_x(Grow::Both);

    auto add_memory_label = [&](const std::string& name) {
        NodeRef<Label> label = right_column->add_child<Label>(name, Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_visible(false);
        return label;
    };
    add_memory_label("flash");
    add_memory_label("ram");

    NodeRef<HBox> monitor_row = right_column->add_child<HBox>("monitor_row", Vec2{0, 0});
    monitor_row->set_separation(2);
    monitor_row->set_content_alignment(ContentAlignment::Begin);
    monitor_row->set_anchor_left(0.0f);
    monitor_row->set_anchor_right(1.0f);
    monitor_row->set_grow_x(Grow::Both);

    NodeRef<Button> monitor_button =
        monitor_row->add_child<Button>("monitor_button", Vec2{0, 0});
    monitor_button->set_anchor_preset(AnchorPreset::TopLeft);
    monitor_button->set_text("Abrir monitor");
    style_button(*monitor_button.get(), "BLUE", "BRIGHT_BLUE", "BLACK");

    NodeRef<Button> baud_button = monitor_row->add_child<Button>("baud_button", Vec2{0, 0});
    baud_button->set_anchor_preset(AnchorPreset::TopLeft);
    baud_button->set_text("Baud: 9600");
    style_button(*baud_button.get(), "BLUE", "BRIGHT_BLUE", "BLACK");

    NodeRef<Label> activity_title =
        right_column->add_child<Label>("activity_title", Vec2{0, 0});
    activity_title->set_fit_content(true);
    activity_title->set_anchor_left(0.0f);
    activity_title->set_anchor_right(1.0f);
    activity_title->set_grow_x(Grow::Both);
    activity_title->set_text("ACTIVIDAD");
    activity_title->set_text_color("BRIGHT_YELLOW");

    NodeRef<ScrollView> activity = right_column->add_child<ScrollView>("activity", Vec2{0, 0});
    activity->set_anchor_preset(AnchorPreset::FullRect);
    activity->set_grow_y(Grow::Both);
    style_scroll(*activity.get());

    NodeRef<Label> activity_label = activity->add_child<Label>("activity_label", Vec2{0, 0});
    activity_label->set_anchor_preset(AnchorPreset::FullRect);
    activity_label->set_fit_content(true);
    activity_label->set_text_color("WHITE");
    activity_label->set_background_color("BLACK");

    NodeRef<ListView> problems = right_column->add_child<ListView>("problems", Vec2{0, 0});
    problems->set_anchor_preset(AnchorPreset::FullRect);
    problems->set_grow_y(Grow::Both);
    problems->set_visible(false);
    style_list(*problems.get());

    NodeRef<Label> job = right_column->add_child<Label>("job", Vec2{0, 0});
    job->set_anchor_left(0.0f);
    job->set_anchor_right(1.0f);
    job->set_grow_x(Grow::Both);
    job->set_custom_minimum_size({0, 5});
    job->set_clip_children(true);
    job->set_text("Sin actividad. c compila, u sube.");
    job->set_text_color("WHITE");

    NodeRef<HBox> actions = right_column->add_child<HBox>("actions", Vec2{0, 0});
    actions->set_separation(2);
    actions->set_content_alignment(ContentAlignment::Begin);
    actions->set_anchor_left(0.0f);
    actions->set_anchor_right(1.0f);
    actions->set_grow_x(Grow::Both);

    NodeRef<Button> compile_button = actions->add_child<Button>("compile_button", Vec2{0, 0});
    compile_button->set_anchor_preset(AnchorPreset::TopLeft);
    compile_button->set_text("Compilar");
    style_button(*compile_button.get(), "GREEN", "BRIGHT_GREEN", "BLACK");

    NodeRef<Button> upload_button = actions->add_child<Button>("upload_button", Vec2{0, 0});
    upload_button->set_anchor_preset(AnchorPreset::TopLeft);
    upload_button->set_text("Subir");
    style_button(*upload_button.get(), "BLUE", "BRIGHT_BLUE", "BLACK");

    NodeRef<Button> cancel_button = actions->add_child<Button>("cancel_button", Vec2{0, 0});
    cancel_button->set_anchor_preset(AnchorPreset::TopLeft);
    cancel_button->set_text("Cancelar");
    style_button(*cancel_button.get(), "RED", "BRIGHT_RED", "BLACK");
    cancel_button->set_disabled(true);

    NodeRef<Button> quit_button = actions->add_child<Button>("quit_button", Vec2{0, 0});
    quit_button->set_anchor_preset(AnchorPreset::TopLeft);
    quit_button->set_text("Salir");
    style_button(*quit_button.get(), "BRIGHT_BLACK", "WHITE", "WHITE");

    NodeRef<Label> status = main->add_child<Label>("status", Vec2{0, 0});
    status->set_custom_minimum_size({0, 1});
    status->set_clip_children(true);
    status->set_anchor_left(0.0f);
    status->set_anchor_right(1.0f);
    status->set_grow_x(Grow::Both);
    status->set_text_color("BRIGHT_WHITE");

    // --- Overlays -----------------------------------------------------------

    auto make_overlay = [&](const std::string& name) {
        NodeRef<PanelContainer> panel = scene->add_child<PanelContainer>(name, Vec2{0, 0});
        panel->set_anchor_preset(AnchorPreset::FullRect);
        StyleBox& box = panel->get_stylebox();
        box.set_background_color("BLACK");
        box.set_border_style(StyleBorder::ASCII);
        box.set_border_width(1);
        box.set_border_color(Color::from_name("BRIGHT_BLACK"));
        box.set_content_margin(1, 1, 1, 1);
        panel->set_visible(false);
        return panel;
    };

    auto make_box = [](NodeRef<PanelContainer>& panel, const std::string& name) {
        NodeRef<VBox> box = panel->add_child<VBox>(name, Vec2{0, 0});
        box->set_anchor_preset(AnchorPreset::FullRect);
        box->set_separation(1);
        box->set_content_alignment(ContentAlignment::Begin);
        return box;
    };

    auto add_title = [](NodeRef<VBox>& box, const std::string& name,
                        const std::string& text) {
        NodeRef<Label> label = box->add_child<Label>(name, Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_text(text);
        label->set_text_color("BRIGHT_YELLOW");
    };

    auto add_footer = [](NodeRef<VBox>& box, const std::string& name) {
        NodeRef<Label> label = box->add_child<Label>(name, Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_text_color("BRIGHT_BLACK");
    };

    auto add_spacer = [](NodeRef<VBox>& box, const std::string& name) {
        NodeRef<Label> label = box->add_child<Label>(name, Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_grow_y(Grow::Both);
        label->set_text("");
    };

    {
        NodeRef<PanelContainer> panel = make_overlay("help_overlay");
        NodeRef<VBox> box = make_box(panel, "help_box");
        add_title(box, "help_title", "AYUDA");
        NodeRef<Label> text = box->add_child<Label>("help_text", Vec2{0, 0});
        text->set_fit_content(true);
        text->set_anchor_left(0.0f);
        text->set_anchor_right(1.0f);
        text->set_grow_x(Grow::Both);
        text->set_grow_y(Grow::Both);
        text->set_text_color("WHITE");
        add_footer(box, "help_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("settings_overlay");
        NodeRef<VBox> box = make_box(panel, "settings_box");
        add_title(box, "settings_title", "CONFIGURACION");
        NodeRef<ListView> list = box->add_child<ListView>("settings_list", Vec2{0, 0});
        list->set_anchor_preset(AnchorPreset::FullRect);
        list->set_grow_y(Grow::Both);
        style_list(*list.get());
        add_footer(box, "settings_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("search_overlay");
        NodeRef<VBox> box = make_box(panel, "search_box");
        add_title(box, "search_title", "BUSCAR EN LOS ARCHIVOS");
        NodeRef<LineEdit> edit = box->add_child<LineEdit>("search_query", Vec2{0, 0});
        edit->set_anchor_left(0.0f);
        edit->set_anchor_right(1.0f);
        edit->set_grow_x(Grow::Both);
        style_line_edit(*edit.get());
        NodeRef<ListView> list = box->add_child<ListView>("search_results", Vec2{0, 0});
        list->set_anchor_preset(AnchorPreset::FullRect);
        list->set_grow_y(Grow::Both);
        style_list(*list.get());
        add_footer(box, "search_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("new_overlay");
        NodeRef<VBox> box = make_box(panel, "new_box");
        add_title(box, "new_title", "NUEVO SKETCH");
        NodeRef<ListView> list = box->add_child<ListView>("new_templates", Vec2{0, 0});
        list->set_anchor_preset(AnchorPreset::FullRect);
        list->set_grow_y(Grow::Both);
        style_list(*list.get());
        NodeRef<LineEdit> edit = box->add_child<LineEdit>("new_name", Vec2{0, 0});
        edit->set_anchor_left(0.0f);
        edit->set_anchor_right(1.0f);
        edit->set_grow_x(Grow::Both);
        style_line_edit(*edit.get());
        add_footer(box, "new_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("text_overlay");
        NodeRef<VBox> box = make_box(panel, "text_box");
        add_title(box, "text_title", "");
        NodeRef<LineEdit> edit = box->add_child<LineEdit>("text_edit", Vec2{0, 0});
        edit->set_anchor_left(0.0f);
        edit->set_anchor_right(1.0f);
        edit->set_grow_x(Grow::Both);
        style_line_edit(*edit.get());
        add_spacer(box, "text_spacer");
        add_footer(box, "text_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("confirm_overlay");
        NodeRef<VBox> box = make_box(panel, "confirm_box");
        add_title(box, "confirm_title", "CONFIRMAR");
        NodeRef<Label> label = box->add_child<Label>("confirm_label", Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_text_color("WHITE");
        add_spacer(box, "confirm_spacer");
        add_footer(box, "confirm_footer");
    }

    {
        NodeRef<PanelContainer> panel = make_overlay("actions_overlay");
        NodeRef<VBox> box = make_box(panel, "actions_box");
        add_title(box, "actions_title", "ACCIONES");
        NodeRef<ListView> list = box->add_child<ListView>("actions_list", Vec2{0, 0});
        list->set_anchor_preset(AnchorPreset::FullRect);
        list->set_grow_y(Grow::Both);
        style_list(*list.get());
        add_footer(box, "actions_footer");
    }

    scene->attach_script<AppController>(std::move(state), config, root);
    return scene;
}

} // namespace

int run_app(const Config& config) {
    const fs::path root = config.root.empty() ? fs::current_path() : fs::path(config.root);

    std::error_code error;
    if (!fs::is_directory(root, error) || error) {
        std::cerr << "La raiz no es un directorio: " << root << "\n";
        return 1;
    }

    auto state = std::make_shared<SharedState>();

    SceneManager& manager = SceneManager::get_instance();
    manager.change_scene(build_scene(state, config, root));
    manager.set_target_fps(30);
    manager.start_running();
    return 0;
}

} // namespace gatu
