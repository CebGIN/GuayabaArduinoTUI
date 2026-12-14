#include "SettingsPanel.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include <guayaba/Guayaba.hpp>

#include "AppState.hpp"
#include "ArduinoService.hpp"
#include "Config.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

SettingsPanel::SettingsPanel(SharedState& state, Config& config, ArduinoService& service,
                             Callbacks callbacks)
    : state(state), config(config), service(service), callbacks(std::move(callbacks)) {}

void SettingsPanel::build_overlay(Node& scene) {
    NodeRef<PanelContainer> panel = ui::make_overlay(scene, "settings_overlay");
    NodeRef<VBox> box = ui::make_box(panel, "settings_box");
    ui::add_title(box, "settings_title", "CONFIGURACION");
    NodeRef<ListView> list = box->add_child<ListView>("settings_list", Vec2{0, 0});
    list->set_anchor_preset(AnchorPreset::FullRect);
    list->set_grow_y(Grow::Both);
    ui::style_list(*list.get());
    ui::add_footer(box, "settings_footer");
}

void SettingsPanel::bind(Node& root) {
    settings_overlay = root.get_node<PanelContainer>("settings_overlay");
    settings_list = root.get_node<ListView>("settings_overlay/settings_box/settings_list");
    settings_footer =
        root.get_node<Label>("settings_overlay/settings_box/settings_footer");
}

void SettingsPanel::set_overlay_visible(bool visible) {
    if (auto* panel = settings_overlay.get()) panel->set_visible(visible);
}

std::vector<SettingsPanel::FqbnOption> SettingsPanel::known_fqbns() {
    return {
        {"Nano (bootloader viejo)", "arduino:avr:nano:cpu=atmega328old"},
        {"Nano (bootloader nuevo)", "arduino:avr:nano"},
        {"Uno", "arduino:avr:uno"},
        {"Mega 2560", "arduino:avr:mega"},
        {"Leonardo", "arduino:avr:leonardo"},
        {"Micro", "arduino:avr:micro"},
    };
}

void SettingsPanel::build_settings_options() {
    auto append_unique = [](std::vector<std::string>& values, const std::string& value) {
        if (value.empty()) return;
        if (std::find(values.begin(), values.end(), value) == values.end()) {
            values.push_back(value);
        }
    };

    settings_port_options.clear();
    settings_port_options.push_back("auto");

    const BoardInfo board = state.board_snapshot();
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

    const int baud_count = static_cast<int>(std::size(ui::SERIAL_BAUDIOS));
    settings_baud_index = std::clamp(settings_baud_index, 0, baud_count - 1);
}

std::string SettingsPanel::port_label(const std::string& port) const {
    if (port == "auto") {
        const BoardInfo board = state.board_snapshot();
        if (!board.port.empty()) return "auto (" + board.port + ")";
        return "auto (sin puerto detectado)";
    }
    return port;
}

std::string SettingsPanel::fqbn_label(const std::string& fqbn) const {
    for (const FqbnOption& option : settings_fqbn_options) {
        if (option.fqbn == fqbn) return option.label + "  [" + option.fqbn + "]";
    }
    return fqbn;
}

void SettingsPanel::rebuild_settings_items(int select_row) {
    std::vector<std::string> items;
    items.push_back("Puerto   : " + port_label(settings_port));
    items.push_back("Placa    : " + fqbn_label(settings_fqbn));
    items.push_back("Baudios  : "
                    + std::to_string(ui::SERIAL_BAUDIOS[settings_baud_index]));
    items.push_back("FQBN personalizado...");
    items.push_back("Guardar y aplicar");

    if (auto* list = settings_list.get()) {
        list->set_items(std::move(items));
        if (select_row >= 0) list->set_selected(select_row);
    }
}

void SettingsPanel::show_screen() {
    callbacks.begin_overlay();
    rebuild_settings_items(0);
    if (auto* list = settings_list.get()) list->grab_focus();
    if (auto* label = settings_footer.get()) {
        label->set_text("up/down fila   left/right cambiar   Enter elegir   Esc cancelar");
        label->set_text_color("BRIGHT_BLACK");
    }
}

void SettingsPanel::open() {
    settings_port = config.port;
    settings_fqbn = config.fqbn;
    settings_baud_index = callbacks.current_baud_index();
    build_settings_options();
    show_screen();
}

void SettingsPanel::cycle(int delta) {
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
        const int count = static_cast<int>(std::size(ui::SERIAL_BAUDIOS));
        settings_baud_index = (settings_baud_index + delta + count) % count;
    } else {
        return;
    }

    rebuild_settings_items(row);
}

void SettingsPanel::activate(int index) {
    if (index == 3) {
        callbacks.open_custom_fqbn("FQBN PERSONALIZADO", settings_fqbn);
        return;
    }
    if (index == 4) {
        apply_settings();
        return;
    }
    cycle(1);
}

void SettingsPanel::set_custom_fqbn(const std::string& fqbn) {
    settings_fqbn = fqbn;
    show_screen();
}

void SettingsPanel::apply_settings() {
    if (service.busy()) {
        callbacks.log_line("[!] espera a que termine el trabajo en curso");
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
    config.baud = ui::SERIAL_BAUDIOS[settings_baud_index];
    callbacks.set_baud_index(settings_baud_index);

    service.set_port(config.port);
    service.set_fqbn(config.fqbn);

    if (callbacks.monitor_is_open() && (old_port != config.port || old_baud != config.baud)) {
        callbacks.stop_monitor();
        callbacks.log_line("[monitor] reiniciando con la nueva configuracion");
        callbacks.start_monitor();
    }

    std::string error;
    const std::string path = config.config_path.empty() ? default_config_path()
                                                        : config.config_path;
    if (save_config(path, config, &error)) {
        callbacks.log_line("[config] guardado en " + path);
    } else {
        callbacks.log_line("[!] " + error);
    }

    callbacks.log_line("[config] puerto=" + config.port + "  fqbn=" + config.fqbn
                       + "  baud=" + std::to_string(config.baud));
    callbacks.close_overlay();
    service.rescan_now();
    callbacks.refresh_status();
}

} // namespace gatu
