#ifndef GUAYABA_ARDUINO_TUI_UI_SKETCHPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_SKETCHPANEL_HPP

#include <cstdint>
#include <string>

#include <guayaba/Guayaba.hpp>

#include "TreeView.hpp"

namespace gatu {

/*
    Pestana "1 Sketch": arbol con filtro a la izquierda y actividad/log del job
    mas estado del sketch seleccionado a la derecha.
*/
class SketchPanel {
public:
    explicit SketchPanel(guayaba::NodeRef<guayaba::PanelContainer>& page);

    void apply_roles();

    guayaba::NodeRef<guayaba::LineEdit> filter_ref() const { return filter; }
    guayaba::NodeRef<TreeView> tree_ref() const { return tree; }

    void set_activity(const std::string& text);
    void scroll_activity_to_bottom();
    void set_selected_info(const std::string& text, std::uint16_t color);
    void set_job_output(const std::string& text, std::uint16_t color);

private:
    guayaba::NodeRef<guayaba::PanelContainer> page_ref;
    guayaba::NodeRef<guayaba::Label> sketches_title;
    guayaba::NodeRef<guayaba::LineEdit> filter;
    guayaba::NodeRef<TreeView> tree;

    guayaba::NodeRef<guayaba::Label> activity_title;
    guayaba::NodeRef<guayaba::Label> selected_label;
    guayaba::NodeRef<guayaba::ScrollView> activity_scroll;
    guayaba::NodeRef<guayaba::Label> activity_label;
    guayaba::NodeRef<guayaba::Label> job_title;
    guayaba::NodeRef<guayaba::Label> job_output_label;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_SKETCHPANEL_HPP
