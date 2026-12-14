#ifndef GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP

#include <cstdint>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "BoardCatalog.hpp"

namespace gatu {

/*
    Pestana "2 Placa": informacion del puerto/placa activos y selector de FQBN
    con busqueda en el catalogo de placas.
*/
class BoardPanel {
public:
    explicit BoardPanel(guayaba::NodeRef<guayaba::PanelContainer>& page);

    void apply_roles();

    guayaba::NodeRef<guayaba::Button> port_button_ref() const { return port_button; }
    guayaba::NodeRef<guayaba::Button> settings_button_ref() const { return settings_button; }
    guayaba::NodeRef<guayaba::Button> auto_button_ref() const { return auto_button; }
    guayaba::NodeRef<guayaba::Button> custom_button_ref() const { return custom_button; }
    guayaba::NodeRef<guayaba::LineEdit> search_edit_ref() const { return search_edit; }
    guayaba::NodeRef<guayaba::ListView> catalog_list_ref() const { return catalog_list; }

    void set_info(const std::string& text, std::uint16_t color);
    void set_mode(const std::string& text, std::uint16_t color);
    void set_catalog_status(const std::string& text, std::uint16_t color);
    void set_catalog_entries(const std::vector<BoardEntry>& entries,
                             const std::string& active_fqbn);
    const BoardEntry* selected_entry() const;

private:
    guayaba::NodeRef<guayaba::Label> info_label;
    guayaba::NodeRef<guayaba::Label> mode_label;
    guayaba::NodeRef<guayaba::Label> catalog_status;
    guayaba::NodeRef<guayaba::LineEdit> search_edit;
    guayaba::NodeRef<guayaba::ListView> catalog_list;
    guayaba::NodeRef<guayaba::Button> port_button;
    guayaba::NodeRef<guayaba::Button> settings_button;
    guayaba::NodeRef<guayaba::Button> auto_button;
    guayaba::NodeRef<guayaba::Button> custom_button;
    guayaba::NodeRef<guayaba::Label> hint_label;

    std::vector<BoardEntry> entries;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_BOARDPANEL_HPP
