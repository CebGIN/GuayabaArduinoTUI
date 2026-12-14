#ifndef GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP

#include <functional>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

namespace gatu {

class ArduinoService;
struct Config;
class SharedState;

/*
    Panel de configuracion (F2): puerto, FQBN y baudios con guardado atomico
    en el INI. Vive en el overlay de ajustes.
*/
class SettingsPanel {
public:
    struct Callbacks {
        std::function<void()> begin_overlay;
        std::function<void()> close_overlay;
        std::function<void(const std::string& title, const std::string& initial)>
            open_custom_fqbn;
        std::function<void(const std::string&)> log_line;
        std::function<int()> current_baud_index;
        std::function<void(int)> set_baud_index;
        std::function<bool()> monitor_is_open;
        std::function<void()> stop_monitor;
        std::function<void()> start_monitor;
        std::function<void()> refresh_status;
    };

    SettingsPanel(SharedState& state, Config& config, ArduinoService& service,
                  Callbacks callbacks);

    static void build_overlay(guayaba::Node& scene);
    void bind(guayaba::Node& root);

    void open();
    void show_screen();
    void cycle(int delta);
    void activate(int index);
    void set_custom_fqbn(const std::string& fqbn);
    void set_overlay_visible(bool visible);

    guayaba::NodeRef<guayaba::ListView> list_ref() const { return settings_list; }

private:
    struct FqbnOption {
        std::string label;
        std::string fqbn;
    };

    static std::vector<FqbnOption> known_fqbns();
    void build_settings_options();
    std::string port_label(const std::string& port) const;
    std::string fqbn_label(const std::string& fqbn) const;
    void rebuild_settings_items(int select_row);
    void apply_settings();

    SharedState& state;
    Config& config;
    ArduinoService& service;
    Callbacks callbacks;

    guayaba::NodeRef<guayaba::PanelContainer> settings_overlay;
    guayaba::NodeRef<guayaba::ListView> settings_list;
    guayaba::NodeRef<guayaba::Label> settings_footer;

    std::string settings_port;
    std::string settings_fqbn;
    int settings_baud_index = 0;
    std::vector<std::string> settings_port_options;
    std::vector<FqbnOption> settings_fqbn_options;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP
