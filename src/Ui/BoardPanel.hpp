#ifndef GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP

#include <cstdint>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "BoardCatalog.hpp"
#include "BoardProfiles.hpp"

namespace gatu {

/*
    Pestana "2 Placa": informacion del puerto/placa activos, lista de placas
    guardadas por alias (con su modelo y estado de conexion) y selector de FQBN
    con busqueda en el catalogo.
*/
class BoardPanel {
public:
    explicit BoardPanel(guayaba::NodeRef<guayaba::PanelContainer>& page);

    void apply_roles();

    guayaba::NodeRef<guayaba::Button> port_button_ref() const { return port_button; }
    guayaba::NodeRef<guayaba::Button> settings_button_ref() const { return settings_button; }
    guayaba::NodeRef<guayaba::Button> save_button_ref() const { return save_button; }
    guayaba::NodeRef<guayaba::Button> rename_button_ref() const { return rename_button; }
    guayaba::NodeRef<guayaba::Button> delete_button_ref() const { return delete_button; }
    guayaba::NodeRef<guayaba::Button> auto_button_ref() const { return auto_button; }
    guayaba::NodeRef<guayaba::Button> custom_button_ref() const { return custom_button; }
    guayaba::NodeRef<guayaba::LineEdit> search_edit_ref() const { return search_edit; }
    guayaba::NodeRef<guayaba::ListView> catalog_list_ref() const { return catalog_list; }
    guayaba::NodeRef<guayaba::ListView> profile_list_ref() const { return profile_list; }

    void set_info(const std::string& text, std::uint16_t color);
    void set_mode(const std::string& text, std::uint16_t color);
    void set_catalog_status(const std::string& text, std::uint16_t color);
    void set_catalog_entries(const std::vector<BoardEntry>& entries,
                             const std::string& active_fqbn);
    const BoardEntry* selected_entry() const;

    void set_profiles(const std::vector<BoardProfile>& profiles,
                      const std::string& active_alias,
                      const std::vector<DetectedPort>& ports);
    const BoardProfile* selected_profile() const;
    bool has_profiles() const { return !profiles.empty(); }

private:
    guayaba::NodeRef<guayaba::Label> info_label;
    guayaba::NodeRef<guayaba::Label> mode_label;
    guayaba::NodeRef<guayaba::Label> catalog_status;
    guayaba::NodeRef<guayaba::Label> profile_title;
    guayaba::NodeRef<guayaba::Label> profile_hint;
    guayaba::NodeRef<guayaba::ListView> profile_list;
    guayaba::NodeRef<guayaba::LineEdit> search_edit;
    guayaba::NodeRef<guayaba::ListView> catalog_list;
    guayaba::NodeRef<guayaba::Button> rename_button;
    guayaba::NodeRef<guayaba::Button> delete_button;
    guayaba::NodeRef<guayaba::Button> save_button;
    guayaba::NodeRef<guayaba::Button> port_button;
    guayaba::NodeRef<guayaba::Button> settings_button;
    guayaba::NodeRef<guayaba::Button> auto_button;
    guayaba::NodeRef<guayaba::Button> custom_button;
    guayaba::NodeRef<guayaba::Label> hint_label;

    std::vector<BoardEntry> entries;
    std::vector<BoardProfile> profiles;
    std::string last_active_alias;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP
