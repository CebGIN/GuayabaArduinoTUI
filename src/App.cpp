#include "App.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <iterator>
#include <deque>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "AppState.hpp"
#include "ArduinoService.hpp"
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

class AppController : public Script<Node> {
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
        header = node->get_node<Label>("bg/main/header");
        board_label = node->get_node<Label>("bg/main/split/right/rightbox/board");
        job_label = node->get_node<Label>("bg/main/split/right/rightbox/job");
        status_label = node->get_node<Label>("bg/main/status");
        activity_label = node->get_node<Label>(
            "bg/main/split/right/rightbox/activity/activity_label");
        activity_scroll = node->get_node<ScrollView>("bg/main/split/right/rightbox/activity");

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

        if (auto* label = header.get()) {
            label->set_text("Guayaba Arduino TUI  -  " + shorten(root_path.string(), 96));
        }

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

        log_line("[info] raiz: " + root_path.string());
        log_line("[info] FQBN: " + config.fqbn);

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
        update_status();
        flush_activity();
    }

    void on_unhandled_input(const InputEvent& event) override {
        if (!event.is_key() || !event.pressed || event.ctrl || event.alt) return;

        switch (event.key) {
            case Key::C: compile_selected(); break;
            case Key::U: upload_selected(); break;
            case Key::M: toggle_monitor(); break;
            case Key::R: rescan_tree(); break;
            case Key::Q: quit(); break;
            case Key::ESCAPE: {
                if (auto* edit = filter.get(); edit != nullptr && edit->is_focused()) {
                    edit->release_focus();
                    if (auto* view = tree.get()) view->grab_focus();
                }
                break;
            }
            case Key::UNKNOWN:
                // '/' is not in Key's named set; it arrives as text.
                if (event.text == U'/') {
                    if (auto* edit = filter.get()) edit->grab_focus();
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

    NodeRef<Label> header;
    NodeRef<Label> board_label;
    NodeRef<Label> job_label;
    NodeRef<Label> status_label;
    NodeRef<Label> activity_label;
    NodeRef<ScrollView> activity_scroll;
    NodeRef<LineEdit> filter;
    NodeRef<TreeView> tree;
    NodeRef<Button> monitor_button;
    NodeRef<Button> baud_button;
    NodeRef<Button> compile_button;
    NodeRef<Button> upload_button;
    NodeRef<Button> cancel_button;
    NodeRef<Button> quit_button;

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
        }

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
                switch (job.state) {
                    case JobState::Running: log_line("[..] " + job.message); break;
                    case JobState::Success: log_line("[ok] " + job.message); break;
                    case JobState::Failed: log_line("[error] " + job.message); break;
                    case JobState::Cancelled: log_line("[x] " + job.message); break;
                    case JobState::Idle: break;
                }

                const bool finished = job.state == JobState::Success
                    || job.state == JobState::Failed
                    || job.state == JobState::Cancelled;

                if (finished && resume_monitor_after_job) {
                    resume_monitor_after_job = false;
                    start_monitor();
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
            case JobState::Running: job = snapshot.message; break;
            case JobState::Success: job = "ok"; break;
            case JobState::Failed: job = "error"; break;
            case JobState::Cancelled: job = "cancelado"; break;
            case JobState::Idle: job = "listo"; break;
        }

        std::string text = job + "  |  " + selected_relative()
            + "  |  c compilar  u subir  m monitor  r refrescar  q salir";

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

    NodeRef<ScrollView> activity = right_column->add_child<ScrollView>("activity", Vec2{0, 0});
    activity->set_anchor_preset(AnchorPreset::FullRect);
    style_scroll(*activity.get());

    NodeRef<Label> activity_label = activity->add_child<Label>("activity_label", Vec2{0, 0});
    activity_label->set_anchor_preset(AnchorPreset::FullRect);
    activity_label->set_fit_content(true);
    activity_label->set_text_color("WHITE");
    activity_label->set_background_color("BLACK");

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
