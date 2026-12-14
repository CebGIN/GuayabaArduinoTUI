#include "SettingsPanel.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "AppTheme.hpp"
#include "BoardCatalog.hpp"
#include "Config.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

SettingsPanel::SettingsPanel(Callbacks callbacks) : callbacks(std::move(callbacks)) {}

void SettingsPanel::add_unique(std::vector<std::string>& values, const std::string& value) {
    if (value.empty() && !values.empty()) return;
    if (std::find(values.begin(), values.end(), value) == values.end()) {
        values.push_back(value);
    }
}

void SettingsPanel::add_unique_int(std::vector<int>& values, int value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) {
        values.push_back(value);
    }
}

void SettingsPanel::prepare(const Config& config, const BoardInfo& board) {
    port = config.port.empty() ? "auto" : config.port;
    fqbn = config.fqbn.empty() ? "auto" : config.fqbn;
    editor = config.editor;
    bell = (config.bell == "off") ? "off" : "errors";
    baud = config.baud > 0 ? config.baud : 9600;
    max_depth = config.max_depth < 0 ? 0 : config.max_depth;
    show_hidden = config.show_hidden;

    detected_port = board.port;
    detected_board = board.matching_board;
    detected_fqbn = board.matching_fqbn;

    port_options.clear();
    port_options.push_back("auto");
    for (const DetectedPort& item : board.ports) add_unique(port_options, item.address);
    add_unique(port_options, port);

    fqbn_options.clear();
    fqbn_options.push_back("auto");
    add_unique(fqbn_options, board.matching_fqbn);
    for (const BoardEntry& preset : default_board_presets()) {
        add_unique(fqbn_options, preset.fqbn);
    }
    add_unique(fqbn_options, fqbn);

    baud_options.clear();
    for (int value : ui::SERIAL_BAUDIOS) add_unique_int(baud_options, value);
    add_unique_int(baud_options, baud);
    std::sort(baud_options.begin(), baud_options.end());

    editor_options = {"", "nano", "vim", "micro", "code --wait", "hx"};
    if (std::find(editor_options.begin(), editor_options.end(), editor) == editor_options.end()) {
        editor_options.push_back(editor);
    }

    bell_options = {"errors", "off"};

    depth_options.clear();
    for (int depth = 0; depth <= 8; ++depth) depth_options.push_back(depth);
    add_unique_int(depth_options, max_depth);
    std::sort(depth_options.begin(), depth_options.end());
}

std::unique_ptr<Node> SettingsPanel::build_overlay() {
    ui::DialogLayout layout =
        ui::make_dialog("settings_overlay", 0.10f, 0.90f, 0.06f, 0.94f);
    settings_overlay = layout.panel;

    settings_title = ui::add_stretched_label(layout.body, "settings_title",
                                             "CONFIGURACION",
                                             ui::palette::kAccentCyan, 1);
    settings_list = ui::add_list(layout.body, "settings_list");
    settings_footer = ui::add_stretched_label(
        layout.body, "settings_footer",
        "↑↓ fila · ←→ cambiar · Enter elegir · Esc cancelar",
        ui::palette::kMuted, 1);

    if (auto* list = settings_list.get()) {
        list->connect_signal<int>("item_activated",
                                  [this](int index) { activate(index); });
    }

    rebuild_items(0);
    return std::unique_ptr<Node>(std::move(layout.root));
}

void SettingsPanel::apply_roles() {
    if (auto* panel = settings_overlay.get()) ui::style_dialog_panel(*panel);
    if (auto* label = settings_title.get()) label->set_text_color(ui::palette::kAccentCyan);
    if (auto* label = settings_footer.get()) label->set_text_color(ui::palette::kMuted);
    if (auto* list = settings_list.get()) ui::style_list(*list);
}

std::string SettingsPanel::port_label() const {
    if (port == "auto") {
        if (!detected_port.empty()) return "auto (detectado: " + detected_port + ")";
        return "auto (picker al arrancar)";
    }
    return port;
}

std::string SettingsPanel::fqbn_label() const {
    if (fqbn == "auto") {
        if (!detected_fqbn.empty()) return "auto (detectado: " + detected_fqbn + ")";
        return "auto (detectar placa)";
    }
    return fqbn;
}

std::string SettingsPanel::editor_label() const {
    if (editor.empty()) return "(auto: $VISUAL/$EDITOR/nano)";
    return editor;
}

void SettingsPanel::rebuild_items(int select_row) {
    std::vector<std::string> items;
    items.push_back("Puerto config   : " + port_label());
    items.push_back("FQBN config     : " + fqbn_label());
    items.push_back("Baudios         : " + std::to_string(baud));
    items.push_back("Editor          : " + editor_label());
    items.push_back("Campana         : " + bell);
    items.push_back("Profundidad     : " + std::to_string(max_depth));
    items.push_back(std::string("Archivos ocultos: ") + (show_hidden ? "si" : "no"));
    items.push_back("FQBN personalizado...");
    items.push_back("Baudios personalizados...");
    items.push_back("Editor personalizado...");
    items.push_back("Guardar y aplicar");
    items.push_back("Cancelar");

    if (auto* list = settings_list.get()) {
        list->set_items(std::move(items));
        if (select_row >= 0) list->set_selected(select_row);
        list->clear_item_colors();
        list->set_item_color(10, ui::palette::kAccentGreen);
        list->set_item_color(11, ui::palette::kMuted);
    }
}

void SettingsPanel::cycle(int delta) {
    if (delta == 0) return;
    auto* list = settings_list.get();
    if (list == nullptr) return;
    const int row = list->selected();

    auto cycle_string = [&](const std::vector<std::string>& options,
                            std::string& value) {
        if (options.empty()) return;
        int index = 0;
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            if (options[static_cast<std::size_t>(i)] == value) {
                index = i;
                break;
            }
        }
        const int count = static_cast<int>(options.size());
        index = ((index + delta) % count + count) % count;
        value = options[static_cast<std::size_t>(index)];
    };

    switch (row) {
        case 0: cycle_string(port_options, port); break;
        case 1: cycle_string(fqbn_options, fqbn); break;
        case 2: {
            if (baud_options.empty()) return;
            int index = 0;
            for (int i = 0; i < static_cast<int>(baud_options.size()); ++i) {
                if (baud_options[static_cast<std::size_t>(i)] == baud) {
                    index = i;
                    break;
                }
            }
            const int count = static_cast<int>(baud_options.size());
            index = ((index + delta) % count + count) % count;
            baud = baud_options[static_cast<std::size_t>(index)];
            break;
        }
        case 3: cycle_string(editor_options, editor); break;
        case 4: cycle_string(bell_options, bell); break;
        case 5: {
            if (depth_options.empty()) return;
            int index = 0;
            for (int i = 0; i < static_cast<int>(depth_options.size()); ++i) {
                if (depth_options[static_cast<std::size_t>(i)] == max_depth) {
                    index = i;
                    break;
                }
            }
            const int count = static_cast<int>(depth_options.size());
            index = ((index + delta) % count + count) % count;
            max_depth = depth_options[static_cast<std::size_t>(index)];
            break;
        }
        case 6: show_hidden = !show_hidden; break;
        default: return;
    }
    rebuild_items(row);
}

void SettingsPanel::activate(int index) {
    switch (index) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
            cycle(1);
            break;
        case 7:
            if (callbacks.open_text) {
                callbacks.open_text(SettingsTextKind::Fqbn, "FQBN PERSONALIZADO",
                                    fqbn == "auto" ? "" : fqbn);
            }
            break;
        case 8:
            if (callbacks.open_text) {
                callbacks.open_text(SettingsTextKind::Baud, "BAUDIOS PERSONALIZADOS",
                                    std::to_string(baud));
            }
            break;
        case 9:
            if (callbacks.open_text) {
                callbacks.open_text(SettingsTextKind::Editor, "EDITOR PERSONALIZADO",
                                    editor);
            }
            break;
        case 10:
            apply_settings();
            break;
        case 11:
            if (callbacks.close_overlay) callbacks.close_overlay();
            break;
        default:
            break;
    }
}

bool SettingsPanel::handle_key(const InputEvent& event) {
    if (!event.is_key() || !event.pressed || event.ctrl || event.alt) return false;
    if (event.key == Key::LEFT) {
        cycle(-1);
        return true;
    }
    if (event.key == Key::RIGHT) {
        cycle(1);
        return true;
    }
    return false;
}

void SettingsPanel::set_custom_fqbn(const std::string& new_fqbn) {
    fqbn = new_fqbn;
    add_unique(fqbn_options, fqbn);
    rebuild_items(7);
}

void SettingsPanel::set_custom_baud(int new_baud) {
    baud = new_baud;
    add_unique_int(baud_options, baud);
    std::sort(baud_options.begin(), baud_options.end());
    rebuild_items(8);
}

void SettingsPanel::set_editor(const std::string& new_editor) {
    editor = new_editor;
    if (std::find(editor_options.begin(), editor_options.end(), editor)
        == editor_options.end()) {
        editor_options.push_back(editor);
    }
    rebuild_items(9);
}

void SettingsPanel::apply_settings() {
    SettingsValues values;
    values.port = port;
    values.fqbn = fqbn;
    values.editor = editor;
    values.bell = bell;
    values.baud = baud;
    values.max_depth = max_depth;
    values.show_hidden = show_hidden;

    std::string error;
    if (callbacks.apply && !callbacks.apply(values, error)) {
        if (auto* label = settings_footer.get()) {
            label->set_text(ui::truncate_text(error, 60));
            label->set_text_color(ui::palette::kError);
        }
        return;
    }
    if (callbacks.close_overlay) callbacks.close_overlay();
}

} // namespace gatu
