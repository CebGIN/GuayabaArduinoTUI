#include "App.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <guayaba/Guayaba.hpp>
#include <guayaba/Scene/SceneManager.hpp>

#include "AppState.hpp"
#include "ArduinoService.hpp"
#include "BoardCatalog.hpp"
#include "BoardProfiles.hpp"
#include "BuildMetrics.hpp"
#include "Config.hpp"
#include "EditorLauncher.hpp"
#include "EditorRunner.hpp"
#include "FileActions.hpp"
#include "Search.hpp"
#include "Selection.hpp"
#include "TreeModel.hpp"
#include "Ui/AppTabContainer.hpp"
#include "Ui/AppTheme.hpp"
#include "Ui/BoardPanel.hpp"
#include "Ui/MonitorPanel.hpp"
#include "Ui/ProblemsPanel.hpp"
#include "Ui/SettingsPanel.hpp"
#include "Ui/SketchPanel.hpp"
#include "Ui/TreeView.hpp"
#include "Ui/UiCommon.hpp"

namespace gatu {

namespace {

namespace fs = std::filesystem;
using namespace guayaba;

constexpr int ACTIVITY_LINES = 800;

std::string timestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%H:%M:%S", &local);
    return buffer;
}

std::string trim_copy(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lower_copy(const std::string& text) {
    std::string out = text;
    for (char& ch : out) {
        const unsigned char value = static_cast<unsigned char>(ch);
        if (value >= 'A' && value <= 'Z') ch = static_cast<char>(value - 'A' + 'a');
    }
    return out;
}

bool alias_same(const std::string& a, const std::string& b) {
    return lower_copy(trim_copy(a)) == lower_copy(trim_copy(b));
}

bool text_matches_query(const std::string& haystack, const std::string& query) {
    const std::string hay = lower_copy(haystack);
    const std::string needle = lower_copy(trim_copy(query));
    return needle.empty() || hay.find(needle) != std::string::npos;
}

std::string profile_identity_summary(const BoardProfile& profile) {
    if (!profile.serial.empty()) return "SN " + profile.serial;
    if (!profile.vid.empty() && !profile.pid.empty()) {
        return "VID:PID " + profile.vid + ":" + profile.pid;
    }
    if (!profile.by_path.empty()) return "USB " + profile.by_path;
    return "sin identificadores USB";
}

bool is_explicit(const std::string& value) {
    return !value.empty() && value != "auto";
}

bool parse_int_strict(const std::string& text, int& out) {
    if (text.empty()) return false;
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(text, &consumed);
        if (consumed != text.size()) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool valid_fqbn_text(const std::string& text, std::string& error) {
    const std::string value = trim_copy(text);
    if (value.empty()) {
        error = "FQBN vacio: usa proveedor:arquitectura:placa";
        return false;
    }
    if (value.find(':') == std::string::npos
        || value.find_first_of(" \t\r\n") != std::string::npos) {
        error = "FQBN invalido: usa proveedor:arquitectura:placa";
        return false;
    }
    return true;
}

class AppController : public Script<Node> {
private:
    enum class OverlayKind {
        Help,
        Settings,
        Search,
        NewSketch,
        Text,
        ConfirmDelete,
        Actions,
        PortPicker,
        FqbnPicker,
        BaudPicker,
    };

    enum class TextPurpose {
        Rename,
        Duplicate,
        BoardCustomFqbn,
        ProfileSave,
        ProfileRename,
        SettingsFqbn,
        SettingsBaud,
        SettingsEditor,
    };

    enum class ConfirmAction {
        DeleteFile,
        DeleteProfile,
        OverwriteProfile,
    };

    enum class PendingAction {
        None,
        Compile,
        Upload,
        UploadAndMonitor,
        OpenMonitor,
        SaveProfile,
    };

    struct OverlayEntry {
        OverlayKind kind = OverlayKind::Help;
        NodeRef<Node> ref;
    };

public:
    AppController(std::shared_ptr<SharedState> state, Config config, fs::path root)
        : state(std::move(state)), config(std::move(config)), root_path(std::move(root)),
          model(std::make_unique<TreeModel>(root_path, this->config.max_depth,
                                            this->config.show_hidden)) {
        service = std::make_unique<ArduinoService>(this->state, this->config);
        BoardCatalogOptions options;
        options.arduino_cli = this->config.arduino_cli;
        // El constructor lee la cache TTL y lanza refresh() en segundo plano si
        // falta o caduco; no se fuerza una recarga que ignoraria la cache fresca.
        board_catalog = std::make_unique<BoardCatalog>(options);
        board_profiles = std::make_unique<BoardProfiles>();
    }

    ~AppController() override {
        if (monitor_panel) monitor_panel->stop();
    }

    void on_attached() override {
        build_ui();

        active_editor = resolve_editor(config.editor);
        log_line("[info] raiz: " + root_path.string());
        log_line("[info] puerto config: " + config.port + "   FQBN config: " + config.fqbn);
        log_line("[info] editor: " + active_editor);

        for (const std::string& warning : config.warnings) {
            log_line("[config] " + warning);
        }

        std::vector<std::string> profile_warnings;
        board_profiles->load(&profile_warnings);
        for (const std::string& warning : profile_warnings) {
            log_line("[perfil] " + warning);
        }
        log_line("[perfil] " + std::to_string(board_profiles->all().size())
                 + " placa(s) guardada(s) en " + board_profiles->path());

        rebuild_tree();
        refresh_catalog_state(true);
        refresh_board_tab(true);
        refresh_from_shared();
        update_status();
        flush_activity();
    }

    void on_enter_tree() override {
        if (entered) return;
        entered = true;

        if (auto* view = sketch_panel ? sketch_panel->tree_ref().get() : nullptr) {
            view->grab_focus();
        }

        // El picker se abre siempre al arrancar si no hay --port/config explicit
        // y no hay puerto de sesion, incluso con una sola placa.
        const PortChoice choice = choose_port(state->board_snapshot().ports,
                                              config.port, session);
        if (choice.needs_picker) {
            open_port_picker(PendingAction::None);
        }
    }

    void on_process(double delta_time) override {
        sync_overlay_stack();

        refresh_accumulator += delta_time;
        if (refresh_accumulator < 0.1) return;
        refresh_accumulator = 0.0;

        if (monitor_panel) monitor_panel->drain();
        refresh_from_shared();
        refresh_catalog_state(false);
        refresh_board_tab(false);
        refresh_overlay_dynamic();
        update_header_status_expiry();
        update_status();
        flush_activity();
    }

    void on_unhandled_input(const InputEvent& event) override {
        if (!event.is_key() || !event.pressed || event.ctrl || event.alt) return;
        if (!overlay_stack.empty()) return;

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
            case Key::P: open_problems_tab(); break;
            case Key::Q: quit(); break;
            case Key::F1: open_help(); break;
            case Key::F2: open_settings(); break;
            case Key::DIGIT_1: select_tab(0, true); break;
            case Key::DIGIT_2: select_tab(1, true); break;
            case Key::DIGIT_3: select_tab(2, true); break;
            case Key::DIGIT_4: select_tab(3, true); break;
            case Key::F4: open_save_profile(); break;
            case Key::F6:
                if (current_tab == 1) begin_rename_profile();
                break;
            case Key::DELETE:
                if (current_tab == 1) begin_delete_profile();
                break;
            case Key::TAB:
                if (event.shift) {
                    FocusManager::get_instance().focus_prev();
                } else {
                    FocusManager::get_instance().focus_next();
                }
                break;
            case Key::ESCAPE: {
                if (auto* edit = sketch_panel->filter_ref().get();
                    edit != nullptr && edit->is_focused()) {
                    edit->release_focus();
                    if (auto* view = sketch_panel->tree_ref().get()) view->grab_focus();
                } else if (problems_panel && problems_panel->list_is_focused()) {
                    if (auto* list = problems_panel->list_ref().get()) list->release_focus();
                }
                break;
            }
            case Key::UNKNOWN:
                // '/' and '?' are not in Key's named set; they arrive as text.
                if (event.text == U'/') {
                    select_tab(0, true);
                    if (auto* edit = sketch_panel->filter_ref().get()) edit->grab_focus();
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
    std::unique_ptr<BoardCatalog> board_catalog;
    std::unique_ptr<BoardProfiles> board_profiles;
    std::unique_ptr<SketchPanel> sketch_panel;
    std::unique_ptr<BoardPanel> board_panel;
    std::unique_ptr<MonitorPanel> monitor_panel;
    std::unique_ptr<ProblemsPanel> problems_panel;
    std::unique_ptr<SettingsPanel> settings_panel;
    BuildMetricsTracker metrics_tracker;
    SessionSelection session;
    std::string active_profile_alias;
    BoardProfile pending_profile;
    std::string pending_profile_alias;
    ConfirmAction confirm_action = ConfirmAction::DeleteFile;

    NodeRef<PanelContainer> background;
    NodeRef<Label> header;
    NodeRef<Label> header_board;
    NodeRef<AppTabContainer> tabs;
    NodeRef<Label> status_label;
    NodeRef<Button> compile_button;
    NodeRef<Button> upload_button;
    NodeRef<Button> cancel_button;
    NodeRef<Button> quit_button;

    std::vector<OverlayEntry> overlay_stack;
    std::vector<SearchHit> search_hits;
    std::vector<std::string> action_ids;
    std::vector<std::string> new_template_keys;
    std::vector<std::string> port_picker_addresses;
    std::vector<std::string> port_picker_filter;
    std::string port_picker_hint;
    std::string port_picker_keep_profile;
    std::vector<BoardEntry> fqbn_picker_entries;
    std::vector<BoardProfile> fqbn_picker_profiles;

    NodeRef<Label> text_title_label;
    NodeRef<Label> text_context;
    NodeRef<LineEdit> text_edit;
    NodeRef<Label> text_footer;
    NodeRef<LineEdit> search_query;
    NodeRef<ListView> search_results;
    NodeRef<Label> search_footer;
    NodeRef<ListView> new_templates;
    NodeRef<LineEdit> new_name;
    NodeRef<Label> new_footer;
    NodeRef<Label> confirm_label;
    NodeRef<Label> confirm_footer;
    NodeRef<ListView> actions_list;
    NodeRef<Label> actions_footer;

    NodeRef<Label> port_picker_status;
    NodeRef<ListView> port_picker_list;
    NodeRef<Button> port_picker_rescan;
    NodeRef<Button> port_picker_continue;
    std::string port_picker_signature;

    NodeRef<Label> fqbn_picker_context;
    NodeRef<LineEdit> fqbn_search_edit;
    NodeRef<ListView> fqbn_picker_list;
    NodeRef<Label> fqbn_picker_status;
    NodeRef<LineEdit> fqbn_custom_edit;
    NodeRef<Label> fqbn_picker_footer;
    std::string fqbn_picker_signature;

    NodeRef<ListView> baud_picker_list;
    NodeRef<LineEdit> baud_custom_edit;
    NodeRef<Label> baud_picker_footer;
    std::vector<int> baud_options;

    fs::path selected_path;
    fs::path pending_path;
    std::deque<std::string> activity;
    bool activity_dirty = false;

    double refresh_accumulator = 0.0;
    bool entered = false;
    int current_tab = 0;

    std::string last_header_text;
    std::string last_header_board_text;
    std::string last_selected_info_text;
    std::string last_job_output_text;
    std::string last_status_text;
    std::string last_board_tab_signature;

    std::uint64_t last_job_generation = 0;
    JobState last_job_state = JobState::Idle;
    std::chrono::steady_clock::time_point job_started_at;
    bool job_timer_running = false;
    std::chrono::steady_clock::time_point header_status_until;
    std::string header_status;
    std::uint16_t header_status_color = ui::palette::kAccentCyan;

    bool catalog_initialized = false;
    bool last_catalog_loading = false;
    bool last_catalog_using_cache = false;
    std::string last_catalog_error;
    std::chrono::system_clock::time_point last_catalog_updated{};
    std::size_t last_catalog_count = 0;

    TextPurpose active_text_purpose = TextPurpose::Rename;
    PendingAction pending_action = PendingAction::None;

    std::string active_editor;

    // --- Small helpers -------------------------------------------------------

    bool selected_is_file() const {
        return !selected_path.empty() && fs::is_regular_file(selected_path);
    }

    bool selected_is_dir() const {
        if (selected_path.empty()) return false;
        std::error_code code;
        return fs::is_directory(selected_path, code) && !code;
    }

    std::string selected_relative() const {
        if (selected_path.empty()) return "(sin seleccion)";
        return model->relative(selected_path);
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

    // --- Build UI ------------------------------------------------------------

    void build_ui() {
        background = node->add_child<PanelContainer>("bg", Vec2{0, 0});
        background->set_anchor_preset(AnchorPreset::FullRect);
        background->set_clip_children(true);

        NodeRef<VBox> shell = background->add_child<VBox>("shell", Vec2{0, 0});
        shell->set_anchor_preset(AnchorPreset::FullRect);
        shell->set_separation(0);
        shell->set_content_alignment(ContentAlignment::Begin);

        header = ui::add_stretched_label(shell, "header", "", ui::palette::kAccentCyan, 1);
        header_board = ui::add_stretched_label(shell, "header_board", "",
                                               ui::palette::kText, 1);

        tabs = shell->add_child<AppTabContainer>("tabs", Vec2{0, 0});
        tabs->set_anchor_preset(AnchorPreset::FullRect);
        tabs->set_grow_y(Grow::Both);
        tabs->set_tab_bar_height(1);
        tabs->set_tab_separation(2);

        auto make_page = [this](const std::string& name) {
            NodeRef<PanelContainer> page =
                tabs->add_child<PanelContainer>(name, Vec2{0, 0});
            page->set_anchor_preset(AnchorPreset::FullRect);
            return page;
        };

        NodeRef<PanelContainer> page_sketch = make_page("tab_sketch");
        NodeRef<PanelContainer> page_board = make_page("tab_board");
        NodeRef<PanelContainer> page_monitor = make_page("tab_monitor");
        NodeRef<PanelContainer> page_problems = make_page("tab_problems");

        tabs->set_tab_title(0, "1 Sketch");
        tabs->set_tab_title(1, "2 Placa");
        tabs->set_tab_title(2, "3 Monitor");
        tabs->set_tab_title(3, "4 Problemas");
        tabs->set_current_tab(0);

        sketch_panel = std::make_unique<SketchPanel>(page_sketch);
        board_panel = std::make_unique<BoardPanel>(page_board);

        MonitorPanel::Callbacks monitor_callbacks;
        monitor_callbacks.log_line = [this](const std::string& line) { log_line(line); };
        monitor_callbacks.refresh_status = [this] {
            refresh_header();
            update_status();
        };
        monitor_callbacks.port_provider = [this] { return provider_port(); };
        monitor_callbacks.open_baud_picker = [this] { open_baud_picker(); };
        monitor_panel = std::make_unique<MonitorPanel>(config.baud,
                                                       std::move(monitor_callbacks));
        monitor_panel->build(page_monitor);

        ProblemsPanel::Callbacks problem_callbacks;
        problem_callbacks.log_line = [this](const std::string& line) { log_line(line); };
        problem_callbacks.relative_display =
            [this](const fs::path& path) { return relative_display(path); };
        problem_callbacks.is_within_root =
            [this](const fs::path& path) { return is_within_root(path); };
        problem_callbacks.select_in_tree =
            [this](const fs::path& path) { select_in_tree(path); };
        problem_callbacks.open_in_editor =
            [this](const fs::path& path, int line) { open_in_editor(path, line); };
        problems_panel = std::make_unique<ProblemsPanel>(std::move(problem_callbacks));
        problems_panel->build(page_problems);

        SettingsPanel::Callbacks settings_callbacks;
        settings_callbacks.apply =
            [this](const SettingsValues& values, std::string& error) {
                return apply_settings_values(values, error);
            };
        settings_callbacks.close_overlay = [this] { close_top_overlay(); };
        settings_callbacks.open_text =
            [this](SettingsTextKind kind, const std::string& title,
                   const std::string& initial) {
                TextPurpose purpose = TextPurpose::SettingsFqbn;
                if (kind == SettingsTextKind::Baud) purpose = TextPurpose::SettingsBaud;
                else if (kind == SettingsTextKind::Editor) {
                    purpose = TextPurpose::SettingsEditor;
                }
                open_text_overlay(purpose, title, initial);
            };
        settings_panel = std::make_unique<SettingsPanel>(std::move(settings_callbacks));

        NodeRef<HBox> actions_row = ui::add_row(shell, "actions", 2);
        compile_button = ui::add_button(actions_row, "compile_button", "Compilar",
                                        ui::ButtonVariant::Primary);
        upload_button = ui::add_button(actions_row, "upload_button", "Subir",
                                       ui::ButtonVariant::Accent);
        cancel_button = ui::add_button(actions_row, "cancel_button", "Cancelar",
                                       ui::ButtonVariant::Danger);
        quit_button = ui::add_button(actions_row, "quit_button", "Salir",
                                     ui::ButtonVariant::Neutral);
        cancel_button->set_disabled(true);

        status_label = ui::add_stretched_label(shell, "status", "",
                                               ui::palette::kText, 1);

        // Tema fijo + roles concretos.
        ui::apply_terminal_theme(*node);
        ui::style_root_panel(*background.get());
        ui::style_page_panel(*page_sketch.get());
        ui::style_page_panel(*page_board.get());
        ui::style_page_panel(*page_monitor.get());
        ui::style_page_panel(*page_problems.get());
        sketch_panel->apply_roles();
        board_panel->apply_roles();
        monitor_panel->apply_roles();
        problems_panel->apply_roles();
        ui::style_button(*compile_button.get(), ui::ButtonVariant::Primary);
        ui::style_button(*upload_button.get(), ui::ButtonVariant::Accent);
        ui::style_button(*cancel_button.get(), ui::ButtonVariant::Danger);
        ui::style_button(*quit_button.get(), ui::ButtonVariant::Neutral);
        header->set_text_color(ui::palette::kAccentCyan);
        header_board->set_text_color(ui::palette::kText);
        status_label->set_text_color(ui::palette::kText);

        if (auto* edit = sketch_panel->filter_ref().get()) {
            edit->set_placeholder("Buscar sketch...");
            edit->connect_script_signal("text_changed", this,
                                        &AppController::on_filter_changed);
            edit->connect_script_signal("text_submitted", this,
                                        &AppController::on_filter_submitted);
        }

        if (auto* view = sketch_panel->tree_ref().get()) {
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

        if (auto* button = board_panel->port_button_ref().get()) {
            button->connect_signal("clicked", [this] { open_port_picker(PendingAction::None); });
        }
        if (auto* button = board_panel->settings_button_ref().get()) {
            button->connect_signal("clicked", [this] { open_settings(); });
        }
        if (auto* button = board_panel->save_button_ref().get()) {
            button->connect_signal("clicked", [this] { open_save_profile(); });
        }
        if (auto* button = board_panel->rename_button_ref().get()) {
            button->connect_signal("clicked", [this] { begin_rename_profile(); });
        }
        if (auto* button = board_panel->delete_button_ref().get()) {
            button->connect_signal("clicked", [this] { begin_delete_profile(); });
        }
        if (auto* list = board_panel->profile_list_ref().get()) {
            list->connect_signal<int>("item_activated", [this](int index) {
                activate_profile_by_index(index);
            });
        }
        if (auto* button = board_panel->auto_button_ref().get()) {
            button->connect_signal("clicked", [this] { use_automatic_fqbn(); });
        }
        if (auto* button = board_panel->custom_button_ref().get()) {
            button->connect_signal("clicked", [this] {
                open_text_overlay(TextPurpose::BoardCustomFqbn, "FQBN PERSONALIZADO",
                                  session.fqbn);
            });
        }
        if (auto* edit = board_panel->search_edit_ref().get()) {
            edit->set_placeholder("Buscar placa o FQBN...");
            edit->connect_signal<std::string>("text_changed",
                                              [this](const std::string&) {
                                                  update_board_catalog_list();
                                              });
        }
        if (auto* list = board_panel->catalog_list_ref().get()) {
            list->connect_signal<int>("item_activated", [this](int index) {
                on_board_catalog_activated(index);
            });
        }
        if (auto* widgets = tabs.get()) {
            widgets->connect_signal<int>("tab_changed", [this](int index) {
                current_tab = index;
            });
        }
    }

    // --- Activity log --------------------------------------------------------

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
        if (sketch_panel) {
            sketch_panel->set_activity(text);
            sketch_panel->scroll_activity_to_bottom();
        }
    }

    // --- Tree ---------------------------------------------------------------

    void rebuild_tree() {
        auto* view = sketch_panel ? sketch_panel->tree_ref().get() : nullptr;
        if (view != nullptr) {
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
            view->clear_item_colors();
            for (int index = 0; index < static_cast<int>(rows.size()); ++index) {
                view->set_item_color(index, rows[index].node->is_dir
                                                ? ui::palette::kAccentCyan
                                                : ui::palette::kText);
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
        update_selected_info();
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
        update_selected_info();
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
        update_selected_info();
        update_status();
    }

    void expand_selected() {
        const int index = sketch_panel && sketch_panel->tree_ref().get()
            ? sketch_panel->tree_ref()->selected() : -1;
        const TreeRow* row = model->row_at(index);
        if (row == nullptr || !row->node->is_dir) return;
        if (row->expanded) return;

        model->set_expanded(row->node->path, true);
        rebuild_tree();
    }

    void collapse_selected() {
        const int index = sketch_panel && sketch_panel->tree_ref().get()
            ? sketch_panel->tree_ref()->selected() : -1;
        const TreeRow* row = model->row_at(index);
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
        if (auto* view = sketch_panel->tree_ref().get()) view->grab_focus();
    }

    void select_in_tree(const fs::path& path) {
        if (auto* edit = sketch_panel->filter_ref().get()) edit->set_text("");
        model->set_filter("");
        model->rescan();
        model->expand_to(path);
        selected_path = path;
        rebuild_tree();

        if (auto* view = sketch_panel->tree_ref().get()) {
            const int index = model->index_of(path);
            if (index >= 0) {
                view->set_selected(index);
                view->grab_focus();
            }
        }
        update_selected_info();
        update_status();
    }

    void select_tab(int index, bool focus_primary) {
        if (!tabs.get()) return;
        tabs->set_current_tab(index);
        current_tab = tabs->get_current_tab();
        if (!focus_primary) return;
        switch (current_tab) {
            case 0:
                if (auto* view = sketch_panel->tree_ref().get()) view->grab_focus();
                break;
            case 1:
                if (board_panel->has_profiles()) {
                    if (auto* list = board_panel->profile_list_ref().get()) list->grab_focus();
                } else if (auto* list = board_panel->catalog_list_ref().get()) {
                    list->grab_focus();
                } else if (auto* button = board_panel->port_button_ref().get()) {
                    button->grab_focus();
                }
                break;
            case 2:
                if (monitor_panel) monitor_panel->focus_primary();
                break;
            case 3:
                if (problems_panel && problems_panel->focus_if_visible()) break;
                break;
            default:
                break;
        }
    }

    void open_problems_tab() {
        select_tab(3, true);
    }

    // --- Job actions / selection --------------------------------------------

    std::string provider_port() const {
        if (is_explicit(config.port)) return config.port;
        if (!session.port.empty()) return session.port;
        return {};
    }

    std::string active_port_address(const BoardInfo& board) const {
        if (is_explicit(config.port)) return config.port;
        if (!session.port.empty()) return session.port;
        if (board.present && !board.port.empty()) return board.port;
        return {};
    }

    DetectedPort find_port(const BoardInfo& board, const std::string& address) const {
        if (!address.empty()) {
            for (const DetectedPort& port : board.ports) {
                if (port.address == address) return port;
            }
        }
        DetectedPort fallback;
        fallback.address = address;
        if (board.present && (address.empty() || address == board.port)) {
            fallback.address = board.port;
            fallback.protocol = board.protocol;
            fallback.protocol_label = board.protocol_label;
            fallback.vid = board.vid;
            fallback.pid = board.pid;
            fallback.serial = board.serial;
            fallback.by_path = board.by_path;
            fallback.board_name = board.matching_board;
            fallback.fqbn = board.matching_fqbn;
            fallback.can_read = board.can_read;
            fallback.can_write = board.can_write;
        }
        return fallback;
    }

    std::string board_display_name(const BoardInfo& board,
                                   const DetectedPort& active) const {
        std::string name = !active.board_name.empty() ? active.board_name
                                                      : board.matching_board;
        if (name.empty() && !active_profile_alias.empty() && board_profiles) {
            const BoardProfile* profile = board_profiles->find(active_profile_alias);
            if (profile != nullptr) name = profile->board_name;
        }
        return name;
    }

    std::string board_name_for_fqbn(const std::string& fqbn) const {
        if (!board_catalog || fqbn.empty()) return {};
        for (const BoardEntry& entry : board_catalog->all()) {
            if (entry.fqbn == fqbn) return entry.name;
        }
        return {};
    }

    FqbnResolution current_fqbn_resolution(const BoardInfo& board,
                                           const std::string& port_address) const {
        const DetectedPort port = find_port(board, port_address);
        return resolve_fqbn(port, board, config.fqbn, session);
    }

    std::string fqbn_display(const BoardInfo& board, const std::string& port_address) const {
        const FqbnResolution resolution = current_fqbn_resolution(board, port_address);
        if (resolution.needs_selection) return "auto (al compilar)";
        const DetectedPort port = find_port(board, port_address);
        const bool detected = !port.fqbn.empty() || !board.matching_fqbn.empty();
        std::string text = resolution.fqbn;
        if (is_explicit(config.fqbn)) text += " (config)";
        else if (!active_profile_alias.empty() && !session.fqbn.empty()) {
            text += " (perfil)";
        } else if (detected) text += " (auto)";
        else text += " (sesion)";
        return text;
    }

    void compile_selected() {
        begin_action(PendingAction::Compile);
    }

    void upload_selected() {
        begin_action(PendingAction::Upload);
    }

    void upload_and_monitor() {
        begin_action(PendingAction::UploadAndMonitor);
    }

    // Si hay un perfil activo, recalcula su puerto antes de una accion que lo
    // necesita. Devuelve true si ya abrio el picker filtrado por ambiguedad.
    bool sync_profile_port_for_action(PendingAction action) {
        if (active_profile_alias.empty() || !board_profiles) return false;
        const BoardProfile* profile = board_profiles->find(active_profile_alias);
        if (profile == nullptr) {
            active_profile_alias.clear();
            return false;
        }
        const BoardInfo board = state->board_snapshot();
        const ProfilePortResolution match = resolve_profile_port(*profile, board.ports);
        if (match.state == ProfilePortState::Matched) {
            if (!is_explicit(config.port) && session.port != match.address) {
                session.port = match.address;
                service->set_port(match.address);
            }
            return false;
        }
        if (match.state == ProfilePortState::Ambiguous) {
            if (!is_explicit(config.port)) {
                session.port.clear();
                service->set_port("auto");
            }
            pending_action = action;
            open_port_picker(
                action, match.candidates,
                "Varias placas coinciden con \"" + profile->alias + "\"; elige el puerto.",
                profile->alias);
            return true;
        }
        // No se reutiliza un puerto de sesion que podria pertenecer a otra placa.
        if (!is_explicit(config.port)) {
            session.port.clear();
            service->set_port("auto");
        }
        return false;
    }

    void begin_action(PendingAction action) {
        if (action == PendingAction::None || action == PendingAction::SaveProfile) return;

        if (action == PendingAction::OpenMonitor) {
            if (monitor_panel->is_open()) {
                select_tab(2, true);
                return;
            }
            if (sync_profile_port_for_action(action)) return;
            const BoardInfo board = state->board_snapshot();
            const PortChoice port_choice =
                choose_port(board.ports, config.port, session);
            if (port_choice.needs_picker) {
                pending_action = action;
                open_port_picker(action);
                return;
            }
            monitor_panel->start();
            if (monitor_panel->is_open()) select_tab(2, true);
            return;
        }

        if (!selected_is_file()) {
            log_line("[!] selecciona un archivo .ino o .cpp en el arbol");
            return;
        }
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso");
            return;
        }

        if (action == PendingAction::Upload || action == PendingAction::UploadAndMonitor) {
            if (sync_profile_port_for_action(action)) return;
        }

        const BoardInfo board = state->board_snapshot();
        std::string port_address;
        if (action == PendingAction::Upload || action == PendingAction::UploadAndMonitor) {
            const PortChoice port_choice =
                choose_port(board.ports, config.port, session);
            if (port_choice.needs_picker) {
                pending_action = action;
                open_port_picker(action);
                return;
            }
            port_address = port_choice.port;
        } else {
            port_address = active_port_address(board);
        }

        const DetectedPort port = find_port(board, port_address);
        const FqbnResolution resolution =
            resolve_fqbn(port, board, config.fqbn, session);
        if (resolution.needs_selection) {
            pending_action = action;
            open_fqbn_picker(action);
            return;
        }

        service->set_fqbn(resolution.fqbn);

        if (action == PendingAction::Compile) {
            if (!service->start_compile(selected_path)) {
                log_line("[!] hay un trabajo en curso");
            }
            return;
        }

        monitor_panel->close_for_upload(action == PendingAction::UploadAndMonitor);
        if (!service->start_upload(selected_path, port_address)) {
            log_line("[!] hay un trabajo en curso");
        }
    }

    void cancel_job() {
        if (!service->busy()) return;
        service->cancel();
        log_line("[..] cancelando...");
    }

    void quit() {
        if (monitor_panel) monitor_panel->stop();
        SceneManager::get_instance().stop_running();
    }

    void toggle_monitor() {
        if (monitor_panel->is_open()) {
            monitor_panel->toggle();
            return;
        }
        begin_action(PendingAction::OpenMonitor);
    }

    void rescan_ports_from_picker() {
        service->rescan_now();
        log_line("[puerto] reescaneando...");
        if (auto* label = port_picker_status.get()) {
            label->set_text("Buscando puertos...");
            label->set_text_color(ui::palette::kAccentCyan);
        }
        refresh_port_picker(true);
    }

    // --- Board tab / catalog -------------------------------------------------

    void refresh_board_tab(bool force) {
        if (!board_panel) return;
        const BoardInfo board = state->board_snapshot();
        const std::string address = active_port_address(board);
        const DetectedPort active = find_port(board, address);

        std::string signature = board.scan_error + "|" + address + "|" + config.port
            + "|" + config.fqbn + "|" + session.port + "|" + session.fqbn + "|"
            + (board.present ? "1" : "0") + "|" + board.port + "|"
            + board.matching_board + "|" + board.matching_fqbn + "|"
            + board.vid + "|" + board.pid + "|" + board.serial + "|"
            + active_profile_alias + "|";
        if (board_profiles) {
            for (const BoardProfile& profile : board_profiles->all()) {
                signature += profile.alias + "@" + profile.fqbn + "@" + profile.vid
                    + "@" + profile.pid + "@" + profile.serial + "@" + profile.by_path + ";";
            }
        }
        signature += "|";
        for (const DetectedPort& port : board.ports) {
            signature += port.address + "@" + port.vid + "@" + port.pid + "@"
                + port.serial + "@" + port.by_path + ";";
        }
        if (!force && signature == last_board_tab_signature) return;
        last_board_tab_signature = signature;

        refresh_board_profiles(board);

        std::vector<std::string> lines;
        const std::string shown_address = address.empty() ? "(sin puerto)" : address;
        lines.push_back("Puerto: " + shown_address);
        lines.push_back("USB: VID " + (active.vid.empty() ? "?" : active.vid)
                        + " PID " + (active.pid.empty() ? "?" : active.pid));
        lines.push_back("Serial: " + (active.serial.empty() ? "?" : active.serial));
        const std::string board_name = board_display_name(board, active);
        lines.push_back("Placa: " + (board_name.empty() ? "no identificada" : board_name));
        lines.push_back("FQBN: " + fqbn_display(board, address));
        lines.push_back("Perfil: "
                        + (active_profile_alias.empty() ? "(ninguno)" : active_profile_alias));
        const bool can_read = active.can_read || active.can_write;
        const bool can_write = active.can_write;
        const bool has_port = !address.empty();
        const std::string access = !has_port
            ? "-"
            : ((can_read && can_write) ? "OK" : "sin permiso (grupo dialout)");
        lines.push_back("Acceso: " + access);
        lines.push_back("Sesion: puerto=" + (session.port.empty() ? "(auto)" : session.port));
        lines.push_back("Sesion: fqbn=" + (session.fqbn.empty() ? "(auto)" : session.fqbn));
        if (!board.scan_error.empty()) {
            lines.push_back("Escaneo: " + board.scan_error);
        } else {
            lines.push_back("Escaneo: sin errores");
        }

        std::string info;
        for (const std::string& line : lines) {
            if (!info.empty()) info += '\n';
            info += ui::truncate_text(line, 33);
        }
        const std::uint16_t info_color = (!board.scan_error.empty() && board.ports.empty())
            ? ui::palette::kWarning
            : ui::palette::kText;
        board_panel->set_info(info, info_color);

        std::string mode;
        std::uint16_t mode_color = ui::palette::kMuted;
        if (is_explicit(config.fqbn)) {
            mode = "FQBN fijo por config; F2 > FQBN: auto";
            mode_color = ui::palette::kWarning;
        } else if (!active_profile_alias.empty() && !session.fqbn.empty()) {
            mode = "Perfil: " + active_profile_alias + " · FQBN guardado";
            mode_color = ui::palette::kAccentGreen;
        } else if (!session.fqbn.empty()) {
            mode = "FQBN sesion: " + session.fqbn;
            mode_color = ui::palette::kAccentGreen;
        } else if (!active.fqbn.empty() || !board.matching_fqbn.empty()) {
            mode = "FQBN: automatico (detectado)";
            mode_color = ui::palette::kAccentGreen;
        } else {
            mode = "FQBN: automatico (al compilar)";
            mode_color = ui::palette::kAccentCyan;
        }
        board_panel->set_mode(ui::truncate_text(mode, 37), mode_color);
        refresh_header();
    }

    void refresh_board_profiles(const BoardInfo& board) {
        if (!board_panel || !board_profiles) return;
        board_panel->set_profiles(board_profiles->all(), active_profile_alias,
                                  board.ports);
    }

    void update_board_catalog_list() {
        if (!board_panel || !board_catalog) return;
        std::string query;
        if (auto* edit = board_panel->search_edit_ref().get()) query = edit->get_text();
        const BoardInfo board = state->board_snapshot();
        const std::string address = active_port_address(board);
        const FqbnResolution resolution = current_fqbn_resolution(board, address);
        const std::string active_fqbn = resolution.needs_selection ? session.fqbn : resolution.fqbn;
        board_panel->set_catalog_entries(board_catalog->search(query), active_fqbn);
    }

    void refresh_catalog_state(bool force) {
        if (!board_catalog || !board_panel) return;
        const bool loading = board_catalog->loading();
        const bool using_cache = board_catalog->using_cache();
        const std::string error = board_catalog->error();
        const auto updated = board_catalog->last_updated();

        const bool changed = force || !catalog_initialized
            || loading != last_catalog_loading
            || using_cache != last_catalog_using_cache
            || error != last_catalog_error
            || updated != last_catalog_updated;

        if (!changed) return;

        const bool was_loading = last_catalog_loading;
        const std::string previous_error = last_catalog_error;
        catalog_initialized = true;
        last_catalog_loading = loading;
        last_catalog_using_cache = using_cache;
        last_catalog_error = error;
        last_catalog_updated = updated;
        const std::size_t count = board_catalog->all().size();
        last_catalog_count = count;

        if (!was_loading && loading) {
            log_line("[catalogo] cargando placas en segundo plano...");
        }
        if (!error.empty() && error != previous_error) {
            log_line("[!] catalogo: " + error);
        }

        std::string status;
        std::uint16_t color = ui::palette::kMuted;
        if (loading) {
            status = "Catalogo: cargando... (" + std::to_string(count) + " placas)";
            color = ui::palette::kAccentCyan;
        } else if (!error.empty()) {
            status = "Catalogo: " + error + (using_cache ? " (cache)" : " (solo presets)");
            color = ui::palette::kWarning;
        } else if (using_cache) {
            status = "Catalogo: " + std::to_string(count) + " placas (cache)";
            color = ui::palette::kAccentCyan;
        } else {
            status = "Catalogo: " + std::to_string(count) + " placas";
            color = ui::palette::kAccentGreen;
        }
        board_panel->set_catalog_status(ui::truncate_text(status, 37), color);
        update_board_catalog_list();
        refresh_fqbn_picker(true);
    }

    void on_board_catalog_activated(int index) {
        if (!board_catalog) return;
        std::string query;
        if (auto* edit = board_panel->search_edit_ref().get()) query = edit->get_text();
        const std::vector<BoardEntry> entries = board_catalog->search(query);
        if (index < 0 || index >= static_cast<int>(entries.size())) return;
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso; espera para cambiar de placa");
            return;
        }
        const std::string value = entries[static_cast<std::size_t>(index)].fqbn;
        active_profile_alias.clear();
        session.fqbn = value;
        service->set_fqbn(value);
        log_line("[placa] FQBN de sesion: " + value);
        refresh_board_tab(true);
        update_board_catalog_list();
    }

    void use_automatic_fqbn() {
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso; espera para cambiar de placa");
            return;
        }
        if (is_explicit(config.fqbn)) {
            log_line("[info] FQBN fijo por config (" + config.fqbn
                     + "); usa F2 > FQBN: auto para volver a automatico");
            return;
        }
        active_profile_alias.clear();
        session.fqbn.clear();
        log_line("[placa] FQBN automatico (se detecta la placa)");
        service->set_fqbn("auto");
        refresh_board_tab(true);
        update_board_catalog_list();
    }

    // --- Perfiles de placa ---------------------------------------------------

    void activate_profile_by_index(int index) {
        if (!board_profiles) return;
        const std::vector<BoardProfile>& profiles = board_profiles->all();
        if (index < 0 || index >= static_cast<int>(profiles.size())) return;
        apply_profile(profiles[static_cast<std::size_t>(index)], PendingAction::None);
    }

    // Aplica alias + FQBN y resuelve el puerto por identificadores USB.
    bool apply_profile(const BoardProfile& profile, PendingAction action) {
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso; espera para cambiar de placa");
            return false;
        }

        const BoardInfo board = state->board_snapshot();
        const std::string old_runtime_port = runtime_port_value();
        const bool monitor_open = monitor_panel && monitor_panel->is_open();

        active_profile_alias = profile.alias;
        session.fqbn = profile.fqbn;
        service->set_fqbn(is_explicit(config.fqbn) ? config.fqbn : profile.fqbn);
        if (is_explicit(config.fqbn)) {
            log_line("[!] FQBN fijo por config (" + config.fqbn
                     + "); F2 > FQBN: auto para usar el del perfil");
        }

        const ProfilePortResolution match = resolve_profile_port(profile, board.ports);
        std::string state_text;
        if (match.state == ProfilePortState::Matched) {
            if (is_explicit(config.port)) {
                log_line("[!] puerto fijo por config/--port: " + config.port
                         + " (el perfil corresponde a " + match.address + ")");
            } else {
                session.port = match.address;
                service->set_port(match.address);
            }
            state_text = "en " + match.address;
        } else if (match.state == ProfilePortState::Ambiguous) {
            if (!is_explicit(config.port)) {
                session.port.clear();
                service->set_port("auto");
            }
            state_text = "varias placas coinciden ("
                + std::to_string(match.candidates.size()) + ")";
        } else {
            if (!is_explicit(config.port)) {
                session.port.clear();
                service->set_port("auto");
            }
            state_text = "placa no detectada; el puerto se pedira al subir";
        }

        log_line("[perfil] \"" + profile.alias + "\" aplicado: " + profile.fqbn
                 + " · " + state_text);

        if (monitor_open) {
            if (match.state == ProfilePortState::Matched
                && old_runtime_port != runtime_port_value()) {
                monitor_panel->restart_if_open();
            } else if (match.state != ProfilePortState::Matched) {
                monitor_panel->stop();
            }
        }

        refresh_board_tab(true);
        update_board_catalog_list();
        refresh_header();
        update_status();

        if (action == PendingAction::SaveProfile) {
            open_save_profile();
            return true;
        }
        if (match.state == ProfilePortState::Ambiguous) {
            open_port_picker(
                action, match.candidates,
                "Varias placas coinciden con \"" + profile.alias + "\"; elige el puerto.",
                profile.alias);
            return true;
        }
        if (action != PendingAction::None) {
            pending_action = action;
            begin_action(action);
        }
        return true;
    }

    bool save_pending_profile(const std::string& alias, std::string* error) {
        pending_profile.alias = trim_copy(alias);
        if (!board_profiles->upsert(pending_profile, error)) return false;
        active_profile_alias = pending_profile.alias;
        log_line("[perfil] guardada \"" + pending_profile.alias + "\" ("
                 + pending_profile.fqbn + " · "
                 + profile_identity_summary(pending_profile) + ")");
        set_header_status("perfil guardado", ui::palette::kAccentGreen);
        refresh_board_tab(true);
        update_board_catalog_list();
        refresh_header();
        update_status();
        return true;
    }

    void open_save_profile() {
        if (!board_profiles) return;
        const BoardInfo board = state->board_snapshot();
        const std::string address = active_port_address(board);
        const DetectedPort port = find_port(board, address);
        const FqbnResolution resolution = current_fqbn_resolution(board, address);

        if (resolution.needs_selection || resolution.fqbn.empty()) {
            // La placa aun no tiene modelo: pedir FQBN primero y luego seguir
            // con el overlay de alias.
            pending_action = PendingAction::SaveProfile;
            open_fqbn_picker(PendingAction::SaveProfile);
            return;
        }
        if (address.empty()) {
            log_line("[!] no hay placa detectada: conectala por USB para guardar su perfil");
            set_header_status("sin placa para guardar", ui::palette::kWarning);
            select_tab(1, false);
            return;
        }
        const bool has_identity = (!port.vid.empty() && !port.pid.empty())
            || !port.serial.empty() || !port.by_path.empty();
        if (!has_identity) {
            log_line("[!] la placa en " + address
                     + " no reporta VID/PID, serial ni ruta USB; no se puede identificar");
            set_header_status("placa sin IDs USB", ui::palette::kWarning);
            return;
        }

        std::string board_name = !port.board_name.empty()
            ? port.board_name : board.matching_board;
        if (board_name.empty()) board_name = board_name_for_fqbn(resolution.fqbn);
        pending_profile = BoardProfile{};
        pending_profile.fqbn = resolution.fqbn;
        pending_profile.board_name = board_name;
        pending_profile.vid = port.vid;
        pending_profile.pid = port.pid;
        pending_profile.serial = port.serial;
        pending_profile.by_path = port.by_path;

        std::string context = "Placa: "
            + (board_name.empty() ? std::string("(sin nombre)") : board_name)
            + "  [" + pending_profile.fqbn + "]\n"
            + "Puerto actual: " + address + "  ·  "
            + profile_identity_summary(pending_profile);
        if (port.serial.empty()) {
            context += "\nSin serial unico: si hay varias placas iguales se pedira elegir.";
        }
        open_text_overlay(TextPurpose::ProfileSave, "GUARDAR PLACA (ALIAS)",
                          active_profile_alias, context);
    }

    void begin_rename_profile() {
        if (!board_panel || !board_profiles) return;
        const BoardProfile* profile = board_panel->selected_profile();
        if (profile == nullptr) {
            log_line("[!] selecciona una placa guardada en MIS PLACAS para renombrar");
            return;
        }
        pending_profile_alias = profile->alias;
        open_text_overlay(TextPurpose::ProfileRename, "RENOMBRAR PLACA",
                          profile->alias);
    }

    void begin_delete_profile() {
        if (!board_panel || !board_profiles) return;
        const BoardProfile* profile = board_panel->selected_profile();
        if (profile == nullptr) {
            log_line("[!] selecciona una placa guardada en MIS PLACAS para eliminar");
            return;
        }
        pending_profile_alias = profile->alias;
        const std::string model = profile->board_name.empty()
            ? profile->fqbn : profile->board_name + "  [" + profile->fqbn + "]";
        const std::string message = "Eliminar el perfil \"" + profile->alias
            + "\"?\n\n" + model + "\n\nLa placa fisica no se toca; solo se olvida el alias.";
        open_confirm_overlay("ELIMINAR PLACA GUARDADA", message,
                             "Eliminar (y)", ConfirmAction::DeleteProfile);
    }

    // --- Board info / shared state ------------------------------------------

    void refresh_from_shared() {
        const BoardInfo board = state->board_snapshot();
        refresh_board_tab(false);
        refresh_header();

        const JobInfo job = state->job_snapshot();

        if (job.generation != last_job_generation) {
            last_job_generation = job.generation;

            const bool finished = job.state == JobState::Success
                || job.state == JobState::Failed
                || job.state == JobState::Cancelled;

            if (job.state == JobState::Running) {
                if (last_job_state != JobState::Running) {
                    job_started_at = std::chrono::steady_clock::now();
                    job_timer_running = true;
                    problems_panel->reset_for_job();
                    header_status.clear();
                    log_line("[..] " + job.message);
                }
            } else if (finished) {
                double seconds = 0.0;
                if (job_timer_running) {
                    seconds = std::chrono::duration<double>(
                        std::chrono::steady_clock::now() - job_started_at).count();
                }
                job_timer_running = false;

                const std::string suffix = " en " + format_seconds(seconds) + " s";
                switch (job.state) {
                    case JobState::Success:
                        log_line("[ok] " + job.message + suffix);
                        set_header_status("✓ ok", ui::palette::kAccentGreen);
                        break;
                    case JobState::Failed:
                        log_line("[error] " + job.message + suffix);
                        if (config.bell != "off") {
                            std::cout << '\a' << std::flush;
                        }
                        set_header_status("✖ error", ui::palette::kError);
                        break;
                    case JobState::Cancelled:
                        log_line("[x] " + job.message + suffix);
                        set_header_status("cancelado", ui::palette::kWarning);
                        break;
                    case JobState::Running:
                    case JobState::Idle:
                        break;
                }

                const std::string key = !job.source_path.empty()
                    ? job.source_path.string()
                    : (!selected_path.empty() ? selected_path.string() : job.target);
                const BuildMetrics metrics = metrics_tracker.record(key, job.log, seconds);
                problems_panel->apply_job_result(job, metrics);

                const bool monitor_reopened =
                    monitor_panel->finish_job(job.state == JobState::Success);
                if (monitor_reopened) select_tab(2, true);

                if (job.state == JobState::Failed && !problems_panel->list_is_focused()) {
                    if (auto* list = problems_panel->list_ref().get();
                        list != nullptr && list->is_visible()) {
                        select_tab(3, true);
                    }
                }
            }

            last_job_state = job.state;
        }

        const std::string log_tail = ui::tail_lines(job.log, 4);
        const std::string shown = log_tail.empty()
            ? "Sin salida del job."
            : ui::truncate_lines(log_tail, 37);
        if (shown != last_job_output_text) {
            last_job_output_text = shown;
            const std::uint16_t color = log_tail.empty()
                ? ui::palette::kMuted
                : (job.state == JobState::Failed ? ui::palette::kError
                                                 : ui::palette::kText);
            sketch_panel->set_job_output(shown, color);
        }

        const bool busy = service->busy();
        if (auto* button = compile_button.get()) button->set_disabled(busy);
        if (auto* button = upload_button.get()) button->set_disabled(busy);
        if (auto* button = cancel_button.get()) button->set_disabled(!busy);
    }

    // --- Header / status -----------------------------------------------------

    std::string current_job_badge(std::uint16_t& color) const {
        if (!header_status.empty()) {
            color = header_status_color;
            return header_status;
        }
        const JobInfo job = state->job_snapshot();
        switch (job.state) {
            case JobState::Running:
                color = ui::palette::kAccentCyan;
                return "● " + (job.action.empty() ? std::string("trabajando")
                                                   : job.action) + "...";
            case JobState::Success:
                color = ui::palette::kAccentGreen;
                return "● ok";
            case JobState::Failed:
                color = ui::palette::kError;
                return "● error";
            case JobState::Cancelled:
                color = ui::palette::kWarning;
                return "● cancelado";
            case JobState::Idle:
                color = ui::palette::kMuted;
                return "● listo";
        }
        color = ui::palette::kMuted;
        return "● listo";
    }

    void refresh_header() {
        if (!header.get()) return;
        std::uint16_t color = ui::palette::kAccentCyan;
        const std::string badge = current_job_badge(color);
        std::string text = badge + "   Guayaba Arduino TUI  ·  " + root_path.string();
        text = ui::truncate_text(text, 78);
        if (text != last_header_text) {
            last_header_text = text;
            header->set_text(text);
        }
        header->set_text_color(color);

        const BoardInfo board = state->board_snapshot();
        const std::string address = active_port_address(board);
        const DetectedPort active = find_port(board, address);
        const std::string shown_port = address.empty() ? "(sin puerto)" : address;
        const std::string board_name = board_display_name(board, active);
        std::string shown_board = board_name.empty() ? "sin placa" : board_name;
        if (!active_profile_alias.empty()) {
            shown_board += " [" + active_profile_alias + "]";
        }
        std::string shown_fqbn = fqbn_display(board, address);
        static const std::string profile_suffix = " (perfil)";
        if (!active_profile_alias.empty() && !is_explicit(config.fqbn)
            && shown_fqbn.size() >= profile_suffix.size()
            && shown_fqbn.compare(shown_fqbn.size() - profile_suffix.size(),
                                  profile_suffix.size(), profile_suffix) == 0) {
            shown_fqbn.resize(shown_fqbn.size() - profile_suffix.size());
        }
        std::string board_text = "Puerto: " + shown_port + " · ";
        if (!active_profile_alias.empty()) {
            board_text += shown_board;
        } else {
            board_text += "Placa: " + shown_board;
        }
        board_text += " · FQBN: " + shown_fqbn;
        board_text = ui::truncate_text(board_text, 78);
        if (board_text != last_header_board_text) {
            last_header_board_text = board_text;
            if (auto* label = header_board.get()) label->set_text(board_text);
        }
    }

    void set_header_status(const std::string& status, std::uint16_t color) {
        header_status = status;
        header_status_color = color;
        header_status_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        refresh_header();
    }

    void update_header_status_expiry() {
        if (header_status.empty()) return;
        if (std::chrono::steady_clock::now() < header_status_until) return;
        header_status.clear();
        header_status_color = ui::palette::kAccentCyan;
        refresh_header();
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

    void update_selected_info() {
        if (!sketch_panel) return;
        const JobInfo job = state->job_snapshot();
        const char* state = "listo";
        switch (job.state) {
            case JobState::Running: state = "en curso"; break;
            case JobState::Success: state = "ok"; break;
            case JobState::Failed: state = "error"; break;
            case JobState::Cancelled: state = "cancelado"; break;
            case JobState::Idle: state = "listo"; break;
        }
        std::string kind = "sin archivo";
        if (selected_is_file()) kind = "archivo";
        else if (selected_is_dir()) kind = "carpeta";
        std::string text = std::string(state) + "  ·  " + selected_relative()
            + "  ·  " + kind;
        text = ui::truncate_text(text, 37);
        if (text != last_selected_info_text) {
            last_selected_info_text = text;
            sketch_panel->set_selected_info(text, ui::palette::kText);
        }
    }

    void update_status() {
        std::string job = "listo";
        std::uint16_t color = ui::palette::kText;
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
                color = ui::palette::kAccentCyan;
                break;
            }
            case JobState::Success:
                job = "ok";
                color = ui::palette::kAccentGreen;
                break;
            case JobState::Failed:
                job = "error";
                color = ui::palette::kError;
                break;
            case JobState::Cancelled:
                job = "cancelado";
                color = ui::palette::kWarning;
                break;
            case JobState::Idle:
                job = "listo";
                color = ui::palette::kText;
                break;
        }

        std::string text = job + "  |  " + selected_relative()
            + "  |  1-4 pestanas · Tab foco · F1/? ayuda · q salir";
        text = ui::truncate_text(text, 78);
        if (text != last_status_text) {
            last_status_text = text;
            if (auto* label = status_label.get()) label->set_text(text);
        }
        if (auto* label = status_label.get()) label->set_text_color(color);
        update_selected_info();
    }

    // --- Overlay stack -------------------------------------------------------

    void clear_overlay_refs(OverlayKind kind) {
        switch (kind) {
            case OverlayKind::Search:
                search_query = {};
                search_results = {};
                search_footer = {};
                break;
            case OverlayKind::NewSketch:
                new_templates = {};
                new_name = {};
                new_footer = {};
                break;
            case OverlayKind::Text:
                text_title_label = {};
                text_context = {};
                text_edit = {};
                text_footer = {};
                break;
            case OverlayKind::ConfirmDelete:
                confirm_label = {};
                confirm_footer = {};
                break;
            case OverlayKind::Actions:
                actions_list = {};
                actions_footer = {};
                break;
            case OverlayKind::PortPicker:
                port_picker_status = {};
                port_picker_list = {};
                port_picker_rescan = {};
                port_picker_continue = {};
                port_picker_signature.clear();
                port_picker_filter.clear();
                port_picker_hint.clear();
                port_picker_keep_profile.clear();
                break;
            case OverlayKind::FqbnPicker:
                fqbn_picker_context = {};
                fqbn_search_edit = {};
                fqbn_picker_list = {};
                fqbn_picker_status = {};
                fqbn_custom_edit = {};
                fqbn_picker_footer = {};
                fqbn_picker_signature.clear();
                fqbn_picker_profiles.clear();
                break;
            case OverlayKind::BaudPicker:
                baud_picker_list = {};
                baud_custom_edit = {};
                baud_picker_footer = {};
                break;
            case OverlayKind::Help:
            case OverlayKind::Settings:
                break;
        }
    }

    void cancel_pending_for_overlay(OverlayKind kind) {
        if (kind != OverlayKind::PortPicker && kind != OverlayKind::FqbnPicker) return;
        if (pending_action == PendingAction::None) return;
        if (kind == OverlayKind::PortPicker) {
            log_line("[info] sin puerto: accion cancelada");
        } else if (pending_action == PendingAction::SaveProfile) {
            log_line("[info] guardado de placa cancelado");
        } else {
            log_line("[info] seleccion de placa cancelada");
        }
        pending_action = PendingAction::None;
    }

    void sync_overlay_stack() {
        while (!overlay_stack.empty() && !overlay_stack.back().ref.get()) {
            const OverlayKind kind = overlay_stack.back().kind;
            overlay_stack.pop_back();
            clear_overlay_refs(kind);
            cancel_pending_for_overlay(kind);
        }
    }

    void close_top_overlay() {
        if (overlay_stack.empty()) return;
        const OverlayKind kind = overlay_stack.back().kind;
        overlay_stack.pop_back();
        SceneManager::get_instance().pop_overlay();
        clear_overlay_refs(kind);
        refresh_header();
        update_status();
    }

    OverlayKind top_overlay_kind() const {
        return overlay_stack.empty() ? OverlayKind::Help : overlay_stack.back().kind;
    }

    NodeRef<Node> push_overlay_node(
        std::unique_ptr<Node> root, OverlayKind kind, OverlayOptions options,
        const std::function<void(Node&)>& style = nullptr,
        const std::function<bool(const InputEvent&)>& custom_keys = nullptr) {
        ui::apply_terminal_theme(*root);
        if (style) style(*root);
        NodeRef<Node> root_ref(root.get());
        root->attach_script<ui::OverlayKeyScript>(
            [custom_keys, root_ref](const InputEvent& event) {
                if (custom_keys && custom_keys(event)) return true;
                if (event.is_key() && event.pressed && event.key == Key::TAB) {
                    Node* overlay = root_ref.get();
                    if (overlay == nullptr) return true;
                    std::vector<Control*> order =
                        FocusManager::get_instance().get_focusable(overlay);
                    if (order.empty()) return true;
                    Control* current = FocusManager::get_instance().get_focused();
                    int index = -1;
                    for (int i = 0; i < static_cast<int>(order.size()); ++i) {
                        if (order[static_cast<std::size_t>(i)] == current) {
                            index = i;
                            break;
                        }
                    }
                    const int count = static_cast<int>(order.size());
                    int next = 0;
                    if (index >= 0) {
                        next = event.shift ? (index + count - 1) % count
                                           : (index + 1) % count;
                    } else {
                        next = event.shift ? count - 1 : 0;
                    }
                    order[static_cast<std::size_t>(next)]->grab_focus();
                    return true;
                }
                return false;
            });
        NodeRef<Node> ref =
            SceneManager::get_instance().push_overlay(std::move(root), options);
        overlay_stack.push_back(OverlayEntry{kind, ref});
        return ref;
    }

    static OverlayOptions modal_options(bool close_on_outside_click = false) {
        OverlayOptions options;
        options.modal = true;
        options.close_on_escape = true;
        options.close_on_outside_click = close_on_outside_click;
        return options;
    }

    // --- Overlays: help ------------------------------------------------------

    void open_help() {
        if (!overlay_stack.empty()) return;
        ui::DialogLayout layout =
            ui::make_dialog("help_overlay", 0.06f, 0.94f, 0.05f, 0.95f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "help_title", "AYUDA Y ATAJOS", ui::palette::kAccentCyan, 1);
        NodeRef<ScrollView> scroll = ui::add_scroll(layout.body, "help_scroll");
        NodeRef<Label> text = scroll->add_child<Label>("help_text", Vec2{0, 0});
        text->set_anchor_preset(AnchorPreset::FullRect);
        text->set_fit_content(true);
        text->set_text(
            "PESTANAS\n"
            "- 1 / 2 / 3 / 4  Saltar a Sketch, Placa, Monitor, Problemas\n"
            "- Tab              Mover el foco entre controles\n"
            "- Con foco en la barra de pestanas: Left/Right, Home/End\n"
            "\n"
            "ARBOL (pestana 1)\n"
            "- Flechas      mover el cursor\n"
            "- Enter        abrir/cerrar carpeta o elegir archivo\n"
            "- Left/Right   colapsar / expandir carpeta\n"
            "- /            filtrar por nombre\n"
            "- r            refrescar el arbol\n"
            "- e            abrir el archivo en el editor externo\n"
            "\n"
            "COMPILAR Y SUBIR\n"
            "- c            compilar (pide FQBN si la placa es desconocida)\n"
            "- u            compilar y subir\n"
            "- s            compilar, subir y abrir el monitor\n"
            "- p            abrir la pestana Problemas\n"
            "- Enter        en Problemas: abrir en la linea del error\n"
            "\n"
            "ARCHIVOS\n"
            "- n            nuevo sketch desde plantilla\n"
            "- a            acciones: editar, duplicar, renombrar, borrar...\n"
            "- g            buscar texto en todos los archivos\n"
            "\n"
            "PLACA, PERFILES, MONITOR Y AJUSTES\n"
            "- m            abrir/cerrar el monitor serie\n"
            "- F4           guardar placa actual (alias + FQBN + IDs USB)\n"
            "- En pestana 2: Enter aplica perfil guardado; F6 renombra;\n"
            "  Supr elimina. El puerto se resuelve por VID/PID/serial.\n"
            "- F2           puerto, FQBN, baudios, editor, campana, arbol...\n"
            "- El picker de puerto se abre al arrancar si port=auto;\n"
            "  --port DEV lo salta. Las elecciones de sesion no se guardan.\n"
            "- Si la placa es desconocida, al compilar se pide el FQBN\n"
            "  (tus perfiles guardados aparecen primero en el selector).\n"
            "\n"
            "SALIR\n"
            "- q            salir de la TUI   ·   Esc cierra overlays/filtro\n"
            "\n"
            "Los atajos de letra no se disparan dentro de un campo de texto\n"
            "ni con un overlay modal abierto.");
        NodeRef<Label> footer = ui::add_stretched_label(
            layout.body, "help_footer", "Esc, ? o Enter para cerrar",
            ui::palette::kMuted, 1);

        push_overlay_node(
            std::move(layout.root), OverlayKind::Help,
            modal_options(true),
            [panel, title, scroll, text, footer](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                ui::style_scroll(*scroll.get());
                text->set_text_color(ui::palette::kText);
                text->set_background_color(ui::palette::kBackground);
                footer->set_text_color(ui::palette::kMuted);
            },
            [this](const InputEvent& event) {
                if (!event.is_key() || !event.pressed) return false;
                if (event.key == Key::TAB) return false;
                close_top_overlay();
                return true;
            });
    }

    // --- Overlays: settings --------------------------------------------------

    void open_settings() {
        if (!overlay_stack.empty()) return;
        settings_panel->prepare(config, state->board_snapshot());
        std::unique_ptr<Node> root = settings_panel->build_overlay();
        NodeRef<ListView> list = settings_panel->list_ref();
        push_overlay_node(
            std::move(root), OverlayKind::Settings, modal_options(),
            [this](Node&) { settings_panel->apply_roles(); },
            [this](const InputEvent& event) {
                return settings_panel->handle_key(event);
            });
        if (auto* view = list.get()) view->grab_focus();
    }

    bool apply_settings_values(const SettingsValues& values, std::string& error) {
        if (service->busy()) {
            error = "hay un trabajo en curso; cancela o espera";
            return false;
        }

        Config updated = config;
        updated.port = values.port.empty() ? "auto" : values.port;
        updated.fqbn = values.fqbn.empty() ? "auto" : values.fqbn;
        updated.baud = values.baud;
        updated.editor = values.editor;
        updated.bell = (values.bell == "off") ? "off" : "errors";
        updated.max_depth = std::max(0, values.max_depth);
        updated.show_hidden = values.show_hidden;

        const std::string path = updated.config_path.empty()
            ? default_config_path() : updated.config_path;
        if (!save_config(path, updated, &error)) return false;

        const std::string old_runtime_port = runtime_port_value();
        const int old_baud_value = config.baud;
        const bool old_tree_options =
            config.max_depth != updated.max_depth || config.show_hidden != updated.show_hidden;
        const std::string filter_text = model->filter();
        const bool config_selection_changed =
            config.port != updated.port || config.fqbn != updated.fqbn;

        config = updated;
        active_editor = resolve_editor(config.editor);
        if (config_selection_changed) active_profile_alias.clear();

        if (old_tree_options) {
            const fs::path keep = selected_path;
            model = std::make_unique<TreeModel>(root_path, config.max_depth,
                                                config.show_hidden);
            model->set_filter(filter_text);
            selected_path = keep;
            rebuild_tree();
        }

        const std::string runtime_port = runtime_port_value();
        service->set_port(runtime_port);
        service->set_fqbn(is_explicit(config.fqbn) ? config.fqbn
                          : (!session.fqbn.empty() ? session.fqbn : "auto"));

        const bool monitor_open = monitor_panel->is_open();
        const bool baud_changed = old_baud_value != config.baud;
        if (baud_changed) {
            monitor_panel->set_baud(config.baud);
        } else if (monitor_open && old_runtime_port != runtime_port) {
            monitor_panel->restart_if_open();
        }

        log_line("[config] guardado en " + path);
        log_line("[config] puerto=" + config.port + "  fqbn=" + config.fqbn
                 + "  baud=" + std::to_string(config.baud)
                 + "  editor=" + (config.editor.empty() ? "(auto)" : config.editor)
                 + "  bell=" + config.bell
                 + "  max_depth=" + std::to_string(config.max_depth)
                 + "  show_hidden=" + (config.show_hidden ? "true" : "false"));

        service->rescan_now();
        refresh_board_tab(true);
        update_catalog_after_config();
        refresh_header();
        update_status();
        return true;
    }

    std::string runtime_port_value() const {
        if (is_explicit(config.port)) return config.port;
        if (!session.port.empty()) return session.port;
        return "auto";
    }

    void update_catalog_after_config() {
        if (board_panel) update_board_catalog_list();
    }

    // --- Overlays: search ----------------------------------------------------

    void open_search() {
        if (!overlay_stack.empty()) return;
        search_hits.clear();
        ui::DialogLayout layout =
            ui::make_dialog("search_overlay", 0.06f, 0.94f, 0.08f, 0.92f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "search_title", "BUSCAR EN LOS ARCHIVOS",
            ui::palette::kAccentCyan, 1);
        search_query = ui::add_line_edit(layout.body, "search_query",
                                         "Buscar en los archivos...");
        search_results = ui::add_list(layout.body, "search_results");
        search_footer = ui::add_stretched_label(
            layout.body, "search_footer", "Escribe y pulsa Enter; Esc cierra",
            ui::palette::kMuted, 1);

        NodeRef<LineEdit> query_ref = search_query;
        NodeRef<ListView> results_ref = search_results;
        NodeRef<Label> footer_ref = search_footer;
        if (auto* edit = query_ref.get()) {
            edit->connect_signal<std::string>("text_submitted",
                                              [this](const std::string& text) {
                                                  on_search_submitted(text);
                                              });
        }
        if (auto* list = results_ref.get()) {
            list->connect_signal<int>("item_activated", [this](int index) {
                on_search_activated(index);
            });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::Search, modal_options(),
            [panel, title, query_ref, results_ref, footer_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                ui::style_line_edit(*query_ref.get());
                ui::style_list(*results_ref.get());
                footer_ref->set_text_color(ui::palette::kMuted);
            });
        if (auto* edit = search_query.get()) edit->grab_focus();
    }

    void on_search_submitted(const std::string& query) {
        search_hits = search_text(root_path, query);

        std::vector<std::string> items;
        items.reserve(search_hits.size());
        for (const SearchHit& hit : search_hits) {
            items.push_back(relative_display(hit.file) + ":" + std::to_string(hit.line)
                            + "  " + ui::truncate_text(hit.preview, 90));
        }

        if (auto* list = search_results.get()) {
            list->set_items(std::move(items));
            if (!search_hits.empty()) list->set_selected(0);
        }
        if (auto* label = search_footer.get()) {
            if (query.empty()) {
                label->set_text("Escribe y pulsa Enter; Esc cierra");
                label->set_text_color(ui::palette::kMuted);
            } else if (search_hits.empty()) {
                label->set_text("Sin resultados para \"" + query + "\"");
                label->set_text_color(ui::palette::kWarning);
            } else {
                label->set_text(std::to_string(search_hits.size())
                                + " resultados   Enter abre   Esc cierra");
                label->set_text_color(ui::palette::kMuted);
            }
        }

        if (!search_hits.empty()) {
            if (auto* list = search_results.get()) list->grab_focus();
        }
    }

    void on_search_activated(int index) {
        if (index < 0 || index >= static_cast<int>(search_hits.size())) return;
        const SearchHit hit = search_hits[static_cast<std::size_t>(index)];
        close_top_overlay();
        if (fs::exists(hit.file)) select_in_tree(hit.file);
        open_in_editor(hit.file, hit.line);
    }

    // --- Overlays: new sketch ------------------------------------------------

    void open_new_sketch() {
        if (!overlay_stack.empty()) return;
        new_template_keys = {"blink", "serial", "empty"};
        ui::DialogLayout layout =
            ui::make_dialog("new_overlay", 0.16f, 0.84f, 0.16f, 0.86f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "new_title", "NUEVO SKETCH", ui::palette::kAccentCyan, 1);
        new_templates = ui::add_list(layout.body, "new_templates");
        new_name = ui::add_line_edit(layout.body, "new_name", "Nombre del sketch");
        new_footer = ui::add_stretched_label(
            layout.body, "new_footer",
            "Enter en la plantilla y luego en el nombre; Esc cancela",
            ui::palette::kMuted, 1);

        NodeRef<ListView> templates_ref = new_templates;
        NodeRef<LineEdit> name_ref = new_name;
        if (auto* edit = name_ref.get()) {
            edit->set_text("Blink");
            edit->set_caret(edit->get_text().size());
            edit->connect_signal<std::string>("text_submitted",
                                              [this](const std::string& text) {
                                                  on_new_name_submitted(text);
                                              });
        }
        if (auto* list = templates_ref.get()) {
            list->set_items({
                "Blink   - parpadea el LED integrado",
                "Serie   - imprime millis() en el monitor",
                "Vacio   - setup() y loop() vacios",
            });
            list->set_selected(0);
            list->connect_signal<int>("item_activated", [this](int index) {
                on_template_activated(index);
            });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::NewSketch, modal_options(),
            [panel, title, templates_ref, name_ref, footer_ref = new_footer](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                ui::style_list(*templates_ref.get());
                ui::style_line_edit(*name_ref.get());
                footer_ref->set_text_color(ui::palette::kMuted);
            });
        if (auto* list = new_templates.get()) list->grab_focus();
    }

    void on_template_activated(int index) {
        if (index < 0 || index >= static_cast<int>(new_template_keys.size())) return;
        static const char* defaults[] = {"Blink", "Serie", "Sketch"};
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
        if (selected_is_dir()) parent = selected_path;
        else if (!selected_path.empty()) parent = selected_path.parent_path();

        const FileActionResult result = create_sketch(parent, text, key);
        if (!result.ok) {
            log_line("[!] " + result.error);
            if (auto* label = new_footer.get()) {
                label->set_text(ui::truncate_text(result.error, 50));
                label->set_text_color(ui::palette::kError);
            }
            return;
        }

        log_line("[archivo] creado " + relative_display(result.path));
        close_top_overlay();
        select_in_tree(result.path);
    }

    // --- Overlays: text input ------------------------------------------------

    void open_text_overlay(TextPurpose purpose, const std::string& title,
                           const std::string& initial,
                           const std::string& context = {}) {
        active_text_purpose = purpose;
        ui::DialogLayout layout =
            ui::make_dialog("text_overlay", 0.15f, 0.85f, 0.28f, 0.74f);
        NodeRef<PanelContainer> panel = layout.panel;
        text_title_label = ui::add_stretched_label(
            layout.body, "text_title", title, ui::palette::kAccentCyan, 1);
        if (!context.empty()) {
            text_context = ui::add_stretched_label(
                layout.body, "text_context", context, ui::palette::kText, 3);
        } else {
            text_context = {};
        }
        text_edit = ui::add_line_edit(layout.body, "text_edit");
        text_footer = ui::add_stretched_label(
            layout.body, "text_footer", "Enter confirma   Esc cancela",
            ui::palette::kMuted, 1);

        NodeRef<Label> title_ref = text_title_label;
        NodeRef<Label> context_ref = text_context;
        NodeRef<LineEdit> edit_ref = text_edit;
        NodeRef<Label> footer_ref = text_footer;
        if (auto* edit = edit_ref.get()) {
            edit->set_text(initial);
            edit->set_caret(edit->get_text().size());
            edit->connect_signal<std::string>("text_submitted",
                                              [this](const std::string& text) {
                                                  on_text_submitted(text);
                                              });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::Text, modal_options(),
            [panel, title_ref, context_ref, edit_ref, footer_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title_ref->set_text_color(ui::palette::kAccentCyan);
                if (auto* label = context_ref.get()) {
                    label->set_text_color(ui::palette::kText);
                }
                ui::style_line_edit(*edit_ref.get());
                footer_ref->set_text_color(ui::palette::kMuted);
            });
        if (auto* edit = text_edit.get()) edit->grab_focus();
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
        if (active_text_purpose == TextPurpose::ProfileSave) {
            std::string error;
            const std::string alias = trim_copy(text);
            if (profile_alias_error(alias, &error)) {
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 60));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            pending_profile.alias = alias;
            const BoardProfile* existing = board_profiles->find(alias);
            if (existing != nullptr) {
                const std::string message = "Ya existe una placa guardada con alias \""
                    + existing->alias + "\".\n\n"
                    + (existing->board_name.empty()
                        ? existing->fqbn : existing->board_name)
                    + "  [" + existing->fqbn + "]\n\n"
                    + "Sobrescribirla con la placa actual?";
                close_top_overlay();
                open_confirm_overlay("SOBRESCRIBIR PLACA", message,
                                     "Sobrescribir (y)",
                                     ConfirmAction::OverwriteProfile);
                return;
            }
            if (!save_pending_profile(alias, &error)) {
                log_line("[!] " + error);
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 60));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            close_top_overlay();
            return;
        }
        if (active_text_purpose == TextPurpose::ProfileRename) {
            std::string error;
            const std::string alias = trim_copy(text);
            if (profile_alias_error(alias, &error)) {
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 60));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            const std::string old_alias = pending_profile_alias;
            if (alias_same(old_alias, alias) && old_alias == alias) {
                close_top_overlay();
                return;
            }
            if (!board_profiles->rename(old_alias, alias, &error)) {
                log_line("[!] " + error);
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 60));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            if (alias_same(active_profile_alias, old_alias)) {
                active_profile_alias = alias;
            }
            log_line("[perfil] renombrado \"" + old_alias + "\" -> \"" + alias + "\"");
            close_top_overlay();
            refresh_board_tab(true);
            update_board_catalog_list();
            refresh_header();
            return;
        }
        if (active_text_purpose == TextPurpose::SettingsFqbn) {
            std::string error;
            if (!valid_fqbn_text(text, error)) {
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 50));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            settings_panel->set_custom_fqbn(trim_copy(text));
            close_top_overlay();
            return;
        }
        if (active_text_purpose == TextPurpose::SettingsEditor) {
            settings_panel->set_editor(trim_copy(text));
            close_top_overlay();
            return;
        }
        if (active_text_purpose == TextPurpose::SettingsBaud) {
            int value = 0;
            if (!parse_int_strict(trim_copy(text), value)
                || value < ui::MIN_BAUD || value > ui::MAX_BAUD) {
                if (auto* label = text_footer.get()) {
                    label->set_text("Baudios invalidos: entero entre 1 y 4000000");
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            settings_panel->set_custom_baud(value);
            close_top_overlay();
            return;
        }
        if (active_text_purpose == TextPurpose::BoardCustomFqbn) {
            std::string error;
            if (!valid_fqbn_text(text, error)) {
                if (auto* label = text_footer.get()) {
                    label->set_text(ui::truncate_text(error, 50));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            if (service->busy()) {
                if (auto* label = text_footer.get()) {
                    label->set_text("hay un trabajo en curso; cancela o espera");
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            const std::string value = trim_copy(text);
            active_profile_alias.clear();
            session.fqbn = value;
            service->set_fqbn(value);
            log_line("[placa] FQBN de sesion: " + value);
            close_top_overlay();
            refresh_board_tab(true);
            update_board_catalog_list();
            return;
        }

        FileActionResult result;
        if (active_text_purpose == TextPurpose::Rename) {
            result = rename_path(pending_path, text);
        } else {
            result = duplicate_path(pending_path, text);
        }

        if (!result.ok) {
            log_line("[!] " + result.error);
            if (auto* label = text_footer.get()) {
                label->set_text(ui::truncate_text(result.error, 50));
                label->set_text_color(ui::palette::kError);
            }
            return;
        }

        log_line("[archivo] " + std::string(active_text_purpose == TextPurpose::Rename
                                                ? "renombrado a "
                                                : "duplicado como ")
                 + relative_display(result.path));
        close_top_overlay();
        select_in_tree(result.path);
    }

    // --- Overlays: confirm delete --------------------------------------------

    void open_confirm_overlay(const std::string& title_text,
                              const std::string& message,
                              const std::string& action_label,
                              ConfirmAction action) {
        confirm_action = action;
        ui::DialogLayout layout =
            ui::make_dialog("confirm_overlay", 0.18f, 0.82f, 0.24f, 0.78f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "confirm_title", title_text,
            ui::palette::kError, 1);
        confirm_label = ui::add_stretched_label(
            layout.body, "confirm_label", message,
            ui::palette::kText, 4);
        NodeRef<HBox> buttons = ui::add_row(layout.body, "confirm_buttons", 1);
        NodeRef<Button> delete_button = ui::add_button(
            buttons, "delete_button", action_label, ui::ButtonVariant::Danger);
        NodeRef<Button> cancel_button_local = ui::add_button(
            buttons, "cancel_button", "Cancelar (n)", ui::ButtonVariant::Neutral);
        confirm_footer = ui::add_stretched_label(
            layout.body, "confirm_footer", "y confirma   n o Esc cancela",
            ui::palette::kWarning, 1);

        NodeRef<Label> label_ref = confirm_label;
        NodeRef<Label> footer_ref = confirm_footer;
        if (auto* button = delete_button.get()) {
            button->connect_signal("clicked", [this] { confirm_accept(); });
        }
        if (auto* button = cancel_button_local.get()) {
            button->connect_signal("clicked", [this] { close_top_overlay(); });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::ConfirmDelete, modal_options(),
            [panel, title, label_ref, delete_button, cancel_button_local, footer_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kError);
                label_ref->set_text_color(ui::palette::kText);
                ui::style_button(*delete_button.get(), ui::ButtonVariant::Danger);
                ui::style_button(*cancel_button_local.get(), ui::ButtonVariant::Neutral);
                footer_ref->set_text_color(ui::palette::kWarning);
            },
            [this](const InputEvent& event) {
                if (!event.is_key() || !event.pressed) return false;
                if (event.key == Key::TAB) return false;
                if (event.text == U'y' || event.text == U'Y') {
                    confirm_accept();
                    return true;
                }
                if (event.text == U'n' || event.text == U'N') {
                    close_top_overlay();
                    return true;
                }
                return false;
            });
        if (auto* button = cancel_button_local.get()) button->grab_focus();
    }

    void begin_delete() {
        if (selected_path.empty()) {
            log_line("[!] selecciona un archivo o carpeta");
            return;
        }
        pending_path = selected_path;
        open_confirm_overlay("CONFIRMAR BORRADO",
                             "Borrar " + relative_display(pending_path) + " ?\n\n"
                                 + pending_path.string(),
                             "Borrar (y)", ConfirmAction::DeleteFile);
    }

    void confirm_accept() {
        if (confirm_action == ConfirmAction::DeleteProfile) {
            const std::string alias = pending_profile_alias;
            std::string error;
            if (!board_profiles->remove(alias, &error)) {
                log_line("[!] " + error);
                close_top_overlay();
                return;
            }
            if (alias_same(active_profile_alias, alias)) {
                active_profile_alias.clear();
            }
            log_line("[perfil] eliminada \"" + alias + "\"");
            close_top_overlay();
            refresh_board_tab(true);
            update_board_catalog_list();
            refresh_header();
            return;
        }
        if (confirm_action == ConfirmAction::OverwriteProfile) {
            std::string error;
            if (!save_pending_profile(pending_profile.alias, &error)) {
                log_line("[!] " + error);
                if (auto* label = confirm_label.get()) {
                    label->set_text("No se pudo guardar el perfil.\n\n" + error);
                }
                if (auto* label = confirm_footer.get()) {
                    label->set_text(ui::truncate_text(error, 60));
                    label->set_text_color(ui::palette::kError);
                }
                return;
            }
            close_top_overlay();
            return;
        }

        const fs::path target = pending_path;
        const fs::path parent = target.parent_path();
        const FileActionResult result = remove_path(target, root_path);

        if (!result.ok) {
            log_line("[!] " + result.error);
            close_top_overlay();
            return;
        }

        log_line("[archivo] borrado " + relative_display(target));
        close_top_overlay();
        rescan_tree();
        select_in_tree(parent);
    }

    // --- Overlays: actions ---------------------------------------------------

    void open_actions() {
        if (!overlay_stack.empty()) return;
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

        ui::DialogLayout layout =
            ui::make_dialog("actions_overlay", 0.25f, 0.75f, 0.20f, 0.82f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "actions_title", "ACCIONES", ui::palette::kAccentCyan, 1);
        actions_list = ui::add_list(layout.body, "actions_list");
        actions_footer = ui::add_stretched_label(
            layout.body, "actions_footer", "Enter ejecuta   Esc cancela",
            ui::palette::kMuted, 1);

        NodeRef<ListView> list_ref = actions_list;
        if (auto* list = list_ref.get()) {
            list->set_items(std::move(items));
            list->set_selected(0);
            list->connect_signal<int>("item_activated", [this](int index) {
                on_action_activated(index);
            });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::Actions, modal_options(),
            [panel, title, list_ref, footer = actions_footer](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                ui::style_list(*list_ref.get());
                footer->set_text_color(ui::palette::kMuted);
            });
        if (auto* list = actions_list.get()) list->grab_focus();
    }

    void on_action_activated(int index) {
        if (index < 0 || index >= static_cast<int>(action_ids.size())) return;
        const std::string action = action_ids[static_cast<std::size_t>(index)];
        close_top_overlay();
        if (action == "edit") edit_selected();
        else if (action == "new") open_new_sketch();
        else if (action == "duplicate") begin_duplicate();
        else if (action == "rename") begin_rename();
        else if (action == "delete") begin_delete();
        else if (action == "search") open_search();
    }

    // --- Overlays: port picker ----------------------------------------------

    void open_port_picker(PendingAction pending,
                          std::vector<std::string> filter = {},
                          std::string hint = {},
                          std::string keep_profile = {}) {
        if (!overlay_stack.empty()) return;
        pending_action = pending;
        port_picker_filter = std::move(filter);
        port_picker_hint = std::move(hint);
        port_picker_keep_profile = std::move(keep_profile);
        port_picker_signature.clear();
        port_picker_addresses.clear();

        ui::DialogLayout layout =
            ui::make_dialog("port_picker", 0.06f, 0.94f, 0.08f, 0.90f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "port_title", "SELECCIONAR PUERTO",
            ui::palette::kAccentCyan, 1);
        port_picker_status = ui::add_stretched_label(
            layout.body, "port_status", "Buscando puertos...", ui::palette::kAccentCyan, 2);
        port_picker_list = ui::add_list(layout.body, "port_list");
        NodeRef<Label> footer = ui::add_stretched_label(
            layout.body, "port_footer",
            "↑↓ mover  ·  Enter elegir  ·  r reescanear  ·  Esc continuar sin placa",
            ui::palette::kMuted, 1);
        NodeRef<HBox> buttons = ui::add_row(layout.body, "port_buttons", 1);
        port_picker_rescan = ui::add_button(buttons, "port_rescan", "Reescanear (r)",
                                            ui::ButtonVariant::Neutral);
        port_picker_continue = ui::add_button(buttons, "port_continue",
                                              "Continuar sin placa",
                                              ui::ButtonVariant::Neutral);

        NodeRef<ListView> list_ref = port_picker_list;
        NodeRef<Label> status_ref = port_picker_status;
        NodeRef<Button> rescan_ref = port_picker_rescan;
        NodeRef<Button> continue_ref = port_picker_continue;

        if (auto* list = list_ref.get()) {
            list->connect_signal<int>("item_activated", [this](int index) {
                select_port_by_index(index);
            });
        }
        if (auto* button = rescan_ref.get()) {
            button->connect_signal("clicked", [this] { rescan_ports_from_picker(); });
        }
        if (auto* button = continue_ref.get()) {
            button->connect_signal("clicked", [this] { cancel_port_picker(); });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::PortPicker, modal_options(),
            [panel, title, status_ref, list_ref, footer, rescan_ref, continue_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                status_ref->set_text_color(ui::palette::kAccentCyan);
                ui::style_list(*list_ref.get());
                footer->set_text_color(ui::palette::kMuted);
                ui::style_button(*rescan_ref.get(), ui::ButtonVariant::Neutral);
                ui::style_button(*continue_ref.get(), ui::ButtonVariant::Neutral);
            },
            [this](const InputEvent& event) {
                if (!event.is_key() || !event.pressed || event.ctrl || event.alt) return false;
                if (event.key == Key::R || event.text == U'r' || event.text == U'R') {
                    rescan_ports_from_picker();
                    return true;
                }
                return false;
            });

        refresh_port_picker(true);
        if (auto* list = port_picker_list.get()) list->grab_focus();
    }

    void refresh_port_picker(bool force) {
        auto* list = port_picker_list.get();
        auto* status = port_picker_status.get();
        if (list == nullptr) return;

        const BoardInfo board = state->board_snapshot();
        const std::vector<DetectedPort> all_ports = order_ports(board.ports);
        std::vector<DetectedPort> ports;
        if (port_picker_filter.empty()) {
            ports = all_ports;
        } else {
            for (const DetectedPort& port : all_ports) {
                if (std::find(port_picker_filter.begin(), port_picker_filter.end(),
                              port.address) != port_picker_filter.end()) {
                    ports.push_back(port);
                }
            }
        }
        std::string signature = board.scan_error + "|" + port_picker_hint + "|"
            + port_picker_keep_profile + "|";
        for (const DetectedPort& port : ports) {
            signature += port.address + "@" + port.label + "@" + port.board_name
                + "@" + port.fqbn + "@" + port.serial + "@" + port.vid + "@"
                + port.pid + "@" + port.by_path + "@" + (port.can_read ? "r" : "-")
                + (port.can_write ? "w" : "-") + "|";
        }
        if (!force && signature == port_picker_signature) return;
        port_picker_signature = signature;

        auto aliases_for_port = [this, &board](const std::string& address) {
            if (!board_profiles) return std::string();
            std::string aliases;
            for (const BoardProfile& profile : board_profiles->all()) {
                const ProfilePortResolution resolution =
                    resolve_profile_port(profile, board.ports);
                if (resolution.state == ProfilePortState::Matched
                    && resolution.address == address) {
                    if (!aliases.empty()) aliases += ", ";
                    aliases += profile.alias;
                }
            }
            return aliases;
        };

        std::string previous;
        if (const int selected = list->selected();
            selected >= 0 && selected < static_cast<int>(port_picker_addresses.size())) {
            previous = port_picker_addresses[static_cast<std::size_t>(selected)];
        }
        if (previous.empty()) previous = session.port;

        port_picker_addresses.clear();
        std::vector<std::string> items;
        items.reserve(ports.size());
        int selected_index = -1;
        for (int index = 0; index < static_cast<int>(ports.size()); ++index) {
            const DetectedPort& port = ports[static_cast<std::size_t>(index)];
            port_picker_addresses.push_back(port.address);
            std::string item = port.address;
            if (!port.label.empty() && port.label != port.address) {
                item += " (" + port.label + ")";
            }
            item += port.can_write ? "  OK" : "  SIN PERMISO";
            const std::string board_name = !port.board_name.empty()
                ? port.board_name : (port.fqbn.empty() ? "placa desconocida" : port.fqbn);
            item += "  " + board_name;
            if (!port.serial.empty()) item += "  SN:" + port.serial;
            const std::string aliases = aliases_for_port(port.address);
            if (!aliases.empty()) item += "  [perfil: " + aliases + "]";
            items.push_back(std::move(item));
            if (port.address == previous) selected_index = index;
        }
        list->set_items(std::move(items));
        list->clear_item_colors();
        for (int index = 0; index < static_cast<int>(port_picker_addresses.size()); ++index) {
            const bool current = port_picker_addresses[static_cast<std::size_t>(index)]
                == session.port;
            list->set_item_color(index, current ? ui::palette::kAccentGreen
                                                : ui::palette::kText);
        }
        if (selected_index >= 0) list->set_selected(selected_index);
        else if (!ports.empty() && list->selected() < 0) list->set_selected(0);

        if (status != nullptr) {
            std::string line1;
            std::string line2;
            std::uint16_t color = ui::palette::kAccentCyan;
            if (!port_picker_hint.empty() && !ports.empty()) {
                line1 = port_picker_hint;
                line2 = std::to_string(ports.size())
                    + " candidato(s); Enter elige el puerto.";
                color = ui::palette::kWarning;
            } else if (!board.scan_error.empty()) {
                line1 = "Escaneo: " + board.scan_error;
                line2 = ports.empty()
                    ? "Pulsa r para reescanear o Esc para continuar sin placa."
                    : "Elige el puerto; Enter confirma (solo sesion).";
                color = ui::palette::kWarning;
            } else if (ports.empty()) {
                line1 = port_picker_hint.empty()
                    ? "No se detectan puertos todavia."
                    : port_picker_hint;
                line2 = "Conecta la placa y pulsa r, o Esc para continuar sin placa.";
                color = ui::palette::kWarning;
            } else {
                line1 = std::to_string(ports.size())
                    + " puerto(s) detectado(s); elige uno (solo sesion).";
                line2 = is_explicit(config.port)
                    ? "Puerto fijo por config: " + config.port + " (F2 para cambiarlo)."
                    : "r reescanea; Esc continua sin placa.";
                color = ui::palette::kAccentCyan;
            }
            status->set_text(ui::truncate_text(line1, 68) + "\n"
                             + ui::truncate_text(line2, 68));
            status->set_text_color(color);
        }
    }

    void cancel_port_picker() {
        if (pending_action != PendingAction::None) {
            log_line("[info] sin puerto: accion cancelada");
            pending_action = PendingAction::None;
        } else {
            log_line("[puerto] continuar sin placa");
        }
        close_top_overlay();
    }

    void select_port_by_index(int index) {
        if (index < 0 || index >= static_cast<int>(port_picker_addresses.size())) return;
        const std::string address = port_picker_addresses[static_cast<std::size_t>(index)];
        if (is_explicit(config.port)) {
            log_line("[!] puerto fijo por config/--port: " + config.port
                     + " (cambialo en F2)");
            close_top_overlay();
            return;
        }
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso; espera para cambiar de puerto");
            return;
        }
        session.port = address;
        log_line("[puerto] elegido " + address + " (sesion)");
        service->set_port(address);

        const bool monitor_open = monitor_panel && monitor_panel->is_open();
        const PendingAction action = pending_action;
        const std::string keep_profile = port_picker_keep_profile;
        pending_action = PendingAction::None;
        if (keep_profile.empty()) active_profile_alias.clear();
        else active_profile_alias = keep_profile;
        close_top_overlay();
        if (monitor_open) monitor_panel->restart_if_open();
        refresh_board_tab(true);
        refresh_header();
        update_status();
        if (action != PendingAction::None) begin_action(action);
    }

    // --- Overlays: FQBN picker ----------------------------------------------

    void open_fqbn_picker(PendingAction pending) {
        if (!overlay_stack.empty()) return;
        pending_action = pending;
        fqbn_picker_signature.clear();

        const bool for_save = pending == PendingAction::SaveProfile;
        ui::DialogLayout layout =
            ui::make_dialog("fqbn_picker", 0.04f, 0.96f, 0.04f, 0.96f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "fqbn_title",
            for_save ? "ELEGIR MODELO PARA GUARDAR (FQBN)"
                     : "SELECCIONAR PLACA (FQBN)",
            ui::palette::kAccentCyan, 1);
        fqbn_picker_context = ui::add_stretched_label(
            layout.body, "fqbn_context", "", ui::palette::kText, 1);
        fqbn_search_edit = ui::add_line_edit(layout.body, "fqbn_search",
                                             "Buscar placa por nombre o FQBN...");
        fqbn_picker_status = ui::add_stretched_label(
            layout.body, "fqbn_status", "", ui::palette::kMuted, 1);
        fqbn_picker_list = ui::add_list(layout.body, "fqbn_list");
        fqbn_custom_edit = ui::add_line_edit(
            layout.body, "fqbn_custom",
            "FQBN personalizado (proveedor:arquitectura:placa)");
        fqbn_picker_footer = ui::add_stretched_label(
            layout.body, "fqbn_footer",
            "↑↓ elegir  ·  Enter confirma  ·  Esc cancela",
            ui::palette::kMuted, 1);

        const BoardInfo board = state->board_snapshot();
        const std::string address = active_port_address(board);
        std::string context;
        if (for_save) {
            context = "La placa en "
                + (address.empty() ? std::string("el puerto") : address)
                + " aun no tiene modelo; elige el FQBN en el catalogo o escribelo"
                  " para guardar su perfil.";
        } else {
            context = "Placa desconocida en "
                + (address.empty() ? std::string("el puerto") : address)
                + "; elige una de tus placas guardadas, del catalogo o escribe un FQBN.";
        }
        fqbn_picker_context->set_text(ui::truncate_text(context, 68));

        NodeRef<Label> context_ref = fqbn_picker_context;
        NodeRef<LineEdit> search_ref = fqbn_search_edit;
        NodeRef<ListView> list_ref = fqbn_picker_list;
        NodeRef<Label> status_ref = fqbn_picker_status;
        NodeRef<LineEdit> custom_ref = fqbn_custom_edit;
        NodeRef<Label> footer_ref = fqbn_picker_footer;

        if (auto* edit = search_ref.get()) {
            edit->connect_signal<std::string>("text_changed",
                                              [this](const std::string&) {
                                                  refresh_fqbn_picker(true);
                                              });
        }
        if (auto* list = list_ref.get()) {
            list->connect_signal<int>("item_activated", [this](int index) {
                select_fqbn_by_index(index);
            });
        }
        if (auto* edit = custom_ref.get()) {
            edit->connect_signal<std::string>("text_submitted",
                                              [this](const std::string& text) {
                                                  submit_custom_fqbn(text);
                                              });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::FqbnPicker, modal_options(),
            [panel, title, context_ref, search_ref, list_ref, status_ref,
             custom_ref, footer_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                context_ref->set_text_color(ui::palette::kText);
                ui::style_line_edit(*search_ref.get());
                ui::style_list(*list_ref.get());
                status_ref->set_text_color(ui::palette::kMuted);
                ui::style_line_edit(*custom_ref.get());
                footer_ref->set_text_color(ui::palette::kMuted);
            });
        refresh_fqbn_picker(true);
        if (auto* list = fqbn_picker_list.get()) list->grab_focus();
    }

    void refresh_fqbn_picker(bool force) {
        auto* list = fqbn_picker_list.get();
        if (list == nullptr || !board_catalog) return;

        std::string query;
        if (auto* edit = fqbn_search_edit.get()) query = edit->get_text();
        const bool loading = board_catalog->loading();
        const std::string error = board_catalog->error();
        const bool using_cache = board_catalog->using_cache();

        const bool for_save = pending_action == PendingAction::SaveProfile;
        std::string signature = query + "|" + (loading ? "1" : "0") + "|"
            + (using_cache ? "1" : "0") + "|" + error + "|"
            + std::to_string(last_catalog_count) + "|" + active_profile_alias + "|"
            + (for_save ? "save" : "pick") + "|";
        if (board_profiles) {
            for (const BoardProfile& profile : board_profiles->all()) {
                signature += profile.alias + "@" + profile.fqbn + "@" + profile.board_name + ";";
            }
        }
        if (!force && signature == fqbn_picker_signature) return;
        fqbn_picker_signature = signature;

        std::string previous_profile;
        std::string previous_fqbn;
        if (const int selected = list->selected(); selected >= 0) {
            if (selected < static_cast<int>(fqbn_picker_profiles.size())) {
                previous_profile =
                    fqbn_picker_profiles[static_cast<std::size_t>(selected)].alias;
            } else {
                const int entry_index = selected
                    - static_cast<int>(fqbn_picker_profiles.size());
                if (entry_index >= 0
                    && entry_index < static_cast<int>(fqbn_picker_entries.size())) {
                    previous_fqbn = fqbn_picker_entries[
                        static_cast<std::size_t>(entry_index)].fqbn;
                }
            }
        }

        std::vector<BoardProfile> matching_profiles;
        if (board_profiles && !for_save) {
            for (const BoardProfile& profile : board_profiles->all()) {
                const std::string haystack = profile.alias + " " + profile.board_name
                    + " " + profile.fqbn;
                if (text_matches_query(haystack, query)) {
                    matching_profiles.push_back(profile);
                }
            }
        }

        fqbn_picker_profiles = std::move(matching_profiles);
        fqbn_picker_entries = board_catalog->search(query);
        std::vector<std::string> items;
        items.reserve(fqbn_picker_profiles.size() + fqbn_picker_entries.size());
        int selected_index = -1;

        for (int index = 0; index < static_cast<int>(fqbn_picker_profiles.size()); ++index) {
            const BoardProfile& profile =
                fqbn_picker_profiles[static_cast<std::size_t>(index)];
            const std::string model = profile.board_name.empty()
                ? profile.fqbn : profile.board_name + "  [" + profile.fqbn + "]";
            items.push_back("[perfil] " + profile.alias + "  ·  " + model);
            if (!previous_profile.empty() && alias_same(profile.alias, previous_profile)) {
                selected_index = index;
            }
        }
        const int offset = static_cast<int>(fqbn_picker_profiles.size());
        for (int index = 0; index < static_cast<int>(fqbn_picker_entries.size()); ++index) {
            const BoardEntry& entry = fqbn_picker_entries[static_cast<std::size_t>(index)];
            std::string item = entry.preset ? "★ " : "  ";
            item += entry.name + "  [" + entry.fqbn + "]";
            items.push_back(std::move(item));
            if (!previous_fqbn.empty() && entry.fqbn == previous_fqbn) {
                selected_index = offset + index;
            }
        }
        list->set_items(std::move(items));
        list->clear_item_colors();
        for (int index = 0; index < static_cast<int>(fqbn_picker_profiles.size()); ++index) {
            const BoardProfile& profile =
                fqbn_picker_profiles[static_cast<std::size_t>(index)];
            const bool active = !active_profile_alias.empty()
                && alias_same(active_profile_alias, profile.alias);
            list->set_item_color(index, active ? ui::palette::kAccentGreen
                                               : ui::palette::kAccentCyan);
        }
        for (int index = 0; index < static_cast<int>(fqbn_picker_entries.size()); ++index) {
            const BoardEntry& entry =
                fqbn_picker_entries[static_cast<std::size_t>(index)];
            std::uint16_t color = ui::palette::kText;
            if (!session.fqbn.empty() && entry.fqbn == session.fqbn) {
                color = ui::palette::kAccentGreen;
            } else if (entry.preset) {
                color = ui::palette::kAccentCyan;
            }
            list->set_item_color(offset + index, color);
        }
        const int total_items = static_cast<int>(fqbn_picker_profiles.size()
                                                 + fqbn_picker_entries.size());
        if (selected_index >= 0) list->set_selected(selected_index);
        else if (total_items > 0
                 && (list->selected() < 0 || list->selected() >= total_items)) {
            list->set_selected(0);
        }

        if (auto* status = fqbn_picker_status.get()) {
            std::string text;
            std::uint16_t color = ui::palette::kMuted;
            const std::size_t count = fqbn_picker_entries.size();
            const std::string saved_prefix = fqbn_picker_profiles.empty()
                ? std::string()
                : std::to_string(fqbn_picker_profiles.size()) + " guardada(s) · ";
            if (loading) {
                text = saved_prefix + "catalogo: cargando en segundo plano...";
                color = ui::palette::kAccentCyan;
            } else if (!error.empty()) {
                text = saved_prefix + "catalogo: " + error
                    + (using_cache ? " (cache)" : " (solo presets)");
                color = ui::palette::kWarning;
            } else if (using_cache) {
                text = saved_prefix + std::to_string(count) + " en catalogo (cache)";
                color = ui::palette::kAccentCyan;
            } else {
                text = saved_prefix + std::to_string(count) + " en catalogo";
                color = ui::palette::kAccentGreen;
            }
            status->set_text(ui::truncate_text(text, 68));
            status->set_text_color(color);
        }
    }

    void select_fqbn_by_index(int index) {
        if (index < 0) return;
        if (index < static_cast<int>(fqbn_picker_profiles.size())) {
            const BoardProfile profile =
                fqbn_picker_profiles[static_cast<std::size_t>(index)];
            if (service->busy()) {
                log_line("[!] hay un trabajo en curso; espera para cambiar de placa");
                return;
            }
            const PendingAction action = pending_action;
            pending_action = PendingAction::None;
            close_top_overlay();
            if (action == PendingAction::SaveProfile) {
                active_profile_alias.clear();
                session.fqbn = profile.fqbn;
                service->set_fqbn(profile.fqbn);
                refresh_board_tab(true);
                update_board_catalog_list();
                open_save_profile();
                return;
            }
            apply_profile(profile, action);
            return;
        }
        const int entry_index = index - static_cast<int>(fqbn_picker_profiles.size());
        if (entry_index < 0
            || entry_index >= static_cast<int>(fqbn_picker_entries.size())) {
            return;
        }
        const std::string value =
            fqbn_picker_entries[static_cast<std::size_t>(entry_index)].fqbn;
        if (service->busy()) {
            log_line("[!] hay un trabajo en curso; espera para cambiar de placa");
            return;
        }
        active_profile_alias.clear();
        session.fqbn = value;
        service->set_fqbn(value);
        log_line("[placa] FQBN de sesion: " + value);
        const PendingAction action = pending_action;
        pending_action = PendingAction::None;
        close_top_overlay();
        refresh_board_tab(true);
        update_board_catalog_list();
        if (action == PendingAction::SaveProfile) open_save_profile();
        else if (action != PendingAction::None) begin_action(action);
    }

    void submit_custom_fqbn(const std::string& text) {
        std::string error;
        if (!valid_fqbn_text(text, error)) {
            if (auto* label = fqbn_picker_footer.get()) {
                label->set_text(ui::truncate_text(error, 60));
                label->set_text_color(ui::palette::kError);
            }
            return;
        }
        if (service->busy()) {
            if (auto* label = fqbn_picker_footer.get()) {
                label->set_text("hay un trabajo en curso; cancela o espera");
                label->set_text_color(ui::palette::kError);
            }
            return;
        }
        const std::string value = trim_copy(text);
        active_profile_alias.clear();
        session.fqbn = value;
        service->set_fqbn(value);
        log_line("[placa] FQBN de sesion: " + value);
        const PendingAction action = pending_action;
        pending_action = PendingAction::None;
        close_top_overlay();
        refresh_board_tab(true);
        update_board_catalog_list();
        if (action == PendingAction::SaveProfile) open_save_profile();
        else if (action != PendingAction::None) begin_action(action);
    }

    // --- Overlays: baud picker ----------------------------------------------

    void open_baud_picker() {
        if (!overlay_stack.empty()) return;
        baud_options.clear();
        for (int value : ui::SERIAL_BAUDIOS) baud_options.push_back(value);
        if (monitor_panel) {
            const int current = monitor_panel->current_baud();
            if (std::find(baud_options.begin(), baud_options.end(), current)
                == baud_options.end()) {
                baud_options.push_back(current);
                std::sort(baud_options.begin(), baud_options.end());
            }
        }

        ui::DialogLayout layout =
            ui::make_dialog("baud_picker", 0.20f, 0.80f, 0.14f, 0.84f);
        NodeRef<PanelContainer> panel = layout.panel;
        NodeRef<Label> title = ui::add_stretched_label(
            layout.body, "baud_title", "BAUDIOS DEL MONITOR",
            ui::palette::kAccentCyan, 1);
        baud_picker_list = ui::add_list(layout.body, "baud_list");
        baud_custom_edit = ui::add_line_edit(
            layout.body, "baud_custom", "Baudios personalizados (1..4000000)");
        baud_picker_footer = ui::add_stretched_label(
            layout.body, "baud_footer",
            "↑↓ elegir  ·  Enter acepta  ·  Esc cancela",
            ui::palette::kMuted, 1);

        NodeRef<ListView> list_ref = baud_picker_list;
        NodeRef<LineEdit> custom_ref = baud_custom_edit;
        NodeRef<Label> footer_ref = baud_picker_footer;
        if (auto* list = list_ref.get()) {
            std::vector<std::string> items;
            items.reserve(baud_options.size());
            int selected = 0;
            const int current = monitor_panel ? monitor_panel->current_baud() : 9600;
            for (int index = 0; index < static_cast<int>(baud_options.size()); ++index) {
                items.push_back(std::to_string(baud_options[static_cast<std::size_t>(index)])
                                + " bps");
                if (baud_options[static_cast<std::size_t>(index)] == current) selected = index;
            }
            list->set_items(std::move(items));
            list->set_selected(selected);
            list->connect_signal<int>("item_activated", [this](int index) {
                if (index < 0 || index >= static_cast<int>(baud_options.size())) return;
                const int value = baud_options[static_cast<std::size_t>(index)];
                close_top_overlay();
                apply_monitor_baud(value);
            });
        }
        if (auto* edit = custom_ref.get()) {
            edit->connect_signal<std::string>("text_submitted",
                                              [this](const std::string& text) {
                                                  submit_custom_baud(text);
                                              });
        }

        push_overlay_node(
            std::move(layout.root), OverlayKind::BaudPicker, modal_options(),
            [panel, title, list_ref, custom_ref, footer_ref](Node&) {
                ui::style_dialog_panel(*panel.get());
                title->set_text_color(ui::palette::kAccentCyan);
                ui::style_list(*list_ref.get());
                ui::style_line_edit(*custom_ref.get());
                footer_ref->set_text_color(ui::palette::kMuted);
            },
            [this](const InputEvent& event) {
                if (!event.is_key() || !event.pressed) return false;
                if (event.key == Key::TAB) return false;
                return false;
            });
        if (auto* list = baud_picker_list.get()) list->grab_focus();
    }

    void apply_monitor_baud(int value) {
        if (!monitor_panel) return;
        if (value < ui::MIN_BAUD || value > ui::MAX_BAUD) {
            log_line("[!] baudios fuera de rango: " + std::to_string(value));
            return;
        }
        monitor_panel->set_baud(value);
        refresh_header();
        update_status();
    }

    void submit_custom_baud(const std::string& text) {
        int value = 0;
        if (!parse_int_strict(trim_copy(text), value)
            || value < ui::MIN_BAUD || value > ui::MAX_BAUD) {
            if (auto* label = baud_picker_footer.get()) {
                label->set_text("Baudios invalidos: entero entre 1 y 4000000");
                label->set_text_color(ui::palette::kError);
            }
            return;
        }
        close_top_overlay();
        apply_monitor_baud(value);
    }

    void refresh_overlay_dynamic() {
        switch (top_overlay_kind()) {
            case OverlayKind::PortPicker:
                refresh_port_picker(false);
                break;
            case OverlayKind::FqbnPicker:
                refresh_fqbn_picker(false);
                break;
            default:
                break;
        }
    }

    // --- Problems / editor ---------------------------------------------------

    void on_problem_activated(int index) {
        if (problems_panel) problems_panel->on_problem_activated(index);
    }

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
};

std::unique_ptr<Node> build_scene(std::shared_ptr<SharedState> state, const Config& config,
                                  const fs::path& root) {
    auto scene = std::make_unique<Node>("root");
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
