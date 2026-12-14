#ifndef GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "AppState.hpp"

namespace gatu {

class Config;

enum class SettingsTextKind {
    Fqbn,
    Baud,
    Editor,
};

struct SettingsValues {
    std::string port;
    std::string fqbn;
    std::string editor;
    std::string bell;
    int baud = 9600;
    int max_depth = 4;
    bool show_hidden = false;
};

/*
    Overlay de ajustes (F2): puerto, FQBN, baudios, editor, campana, profundidad
    y archivos ocultos. Se construye como overlay modal del motor y se guarda de
    forma atomica al aplicar.
*/
class SettingsPanel {
public:
    struct Callbacks {
        std::function<bool(const SettingsValues&, std::string& error)> apply;
        std::function<void()> close_overlay;
        std::function<void(SettingsTextKind kind, const std::string& title,
                           const std::string& initial)> open_text;
    };

    explicit SettingsPanel(Callbacks callbacks);

    void prepare(const Config& config, const BoardInfo& board);
    std::unique_ptr<guayaba::Node> build_overlay();
    void apply_roles();

    void cycle(int delta);
    void activate(int index);
    bool handle_key(const guayaba::InputEvent& event);

    void set_custom_fqbn(const std::string& fqbn);
    void set_custom_baud(int baud);
    void set_editor(const std::string& editor);

    guayaba::NodeRef<guayaba::ListView> list_ref() const { return settings_list; }

private:
    void rebuild_items(int select_row);
    void apply_settings();
    std::string port_label() const;
    std::string fqbn_label() const;
    std::string editor_label() const;
    void add_unique(std::vector<std::string>& values, const std::string& value);
    void add_unique_int(std::vector<int>& values, int value);

    Callbacks callbacks;

    guayaba::NodeRef<guayaba::PanelContainer> settings_overlay;
    guayaba::NodeRef<guayaba::ListView> settings_list;
    guayaba::NodeRef<guayaba::Label> settings_title;
    guayaba::NodeRef<guayaba::Label> settings_footer;

    std::string port;
    std::string fqbn;
    std::string editor;
    std::string bell = "errors";
    int baud = 9600;
    int max_depth = 4;
    bool show_hidden = false;

    std::string detected_port;
    std::string detected_board;
    std::string detected_fqbn;

    std::vector<std::string> port_options;
    std::vector<std::string> fqbn_options;
    std::vector<int> baud_options;
    std::vector<std::string> editor_options;
    std::vector<std::string> bell_options;
    std::vector<int> depth_options;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_SETTINGSPANEL_HPP
