#ifndef GUAYABA_ARDUINO_TUI_UI_COMMON_HPP
#define GUAYABA_ARDUINO_TUI_UI_COMMON_HPP

#include <string>

#include <guayaba/Guayaba.hpp>

namespace gatu {
namespace ui {

inline constexpr int SERIAL_BAUDIOS[] = {9600, 19200, 38400, 57600, 115200};

inline void style_panel(guayaba::PanelContainer& panel) {
    guayaba::StyleBox& box = panel.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(guayaba::StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(guayaba::Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);
}

inline void style_button(guayaba::Button& button, const std::string& normal,
                         const std::string& hover,
                         const std::string& text_color = "BLACK") {
    button.get_stylebox(guayaba::ButtonState::Normal).set_background_color(normal);
    button.get_stylebox(guayaba::ButtonState::Normal).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(guayaba::ButtonState::Hover).set_background_color(hover);
    button.get_stylebox(guayaba::ButtonState::Hover).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(guayaba::ButtonState::Pressed).set_background_color(hover);
    button.get_stylebox(guayaba::ButtonState::Pressed).set_content_margin(1, 0, 1, 0);
    button.get_stylebox(guayaba::ButtonState::Disabled).set_background_color("BRIGHT_BLACK");
    button.get_stylebox(guayaba::ButtonState::Disabled).set_content_margin(1, 0, 1, 0);

    button.set_text_color(guayaba::ButtonState::Normal, text_color);
    button.set_text_color(guayaba::ButtonState::Hover, text_color);
    button.set_text_color(guayaba::ButtonState::Pressed, text_color);
    button.set_text_color(guayaba::ButtonState::Disabled, "WHITE");
}

inline void style_line_edit(guayaba::LineEdit& edit) {
    guayaba::StyleBox& box = edit.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(guayaba::StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(guayaba::Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);
    edit.set_text_color("WHITE");
    edit.set_placeholder_color("BRIGHT_BLACK");
}

inline void style_list(guayaba::ListView& list) {
    guayaba::StyleBox& box = list.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(guayaba::StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(guayaba::Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(0, 0, 0, 0);
    list.set_text_color("WHITE");
    list.set_selection_background_color("BLUE");
    list.set_selection_text_color("BRIGHT_WHITE");
}

inline void style_scroll(guayaba::ScrollView& view) {
    guayaba::StyleBox& box = view.get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(guayaba::StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(guayaba::Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 0, 1, 0);

    view.get_track_stylebox().set_background_color("BRIGHT_BLACK");
    view.get_handle_stylebox().set_background_color("WHITE");
}

inline guayaba::NodeRef<guayaba::PanelContainer> make_overlay(guayaba::Node& scene,
                                                              const std::string& name) {
    guayaba::NodeRef<guayaba::PanelContainer> panel =
        scene.add_child<guayaba::PanelContainer>(name, guayaba::Vec2{0, 0});
    panel->set_anchor_preset(guayaba::AnchorPreset::FullRect);
    guayaba::StyleBox& box = panel->get_stylebox();
    box.set_background_color("BLACK");
    box.set_border_style(guayaba::StyleBorder::ASCII);
    box.set_border_width(1);
    box.set_border_color(guayaba::Color::from_name("BRIGHT_BLACK"));
    box.set_content_margin(1, 1, 1, 1);
    panel->set_visible(false);
    return panel;
}

inline guayaba::NodeRef<guayaba::VBox> make_box(
    guayaba::NodeRef<guayaba::PanelContainer>& panel, const std::string& name) {
    guayaba::NodeRef<guayaba::VBox> box =
        panel->add_child<guayaba::VBox>(name, guayaba::Vec2{0, 0});
    box->set_anchor_preset(guayaba::AnchorPreset::FullRect);
    box->set_separation(1);
    box->set_content_alignment(guayaba::ContentAlignment::Begin);
    return box;
}

inline void add_title(guayaba::NodeRef<guayaba::VBox>& box, const std::string& name,
                      const std::string& text) {
    guayaba::NodeRef<guayaba::Label> label =
        box->add_child<guayaba::Label>(name, guayaba::Vec2{0, 0});
    label->set_fit_content(true);
    label->set_anchor_left(0.0f);
    label->set_anchor_right(1.0f);
    label->set_grow_x(guayaba::Grow::Both);
    label->set_text(text);
    label->set_text_color("BRIGHT_YELLOW");
}

inline void add_footer(guayaba::NodeRef<guayaba::VBox>& box, const std::string& name) {
    guayaba::NodeRef<guayaba::Label> label =
        box->add_child<guayaba::Label>(name, guayaba::Vec2{0, 0});
    label->set_fit_content(true);
    label->set_anchor_left(0.0f);
    label->set_anchor_right(1.0f);
    label->set_grow_x(guayaba::Grow::Both);
    label->set_text_color("BRIGHT_BLACK");
}

inline void add_spacer(guayaba::NodeRef<guayaba::VBox>& box, const std::string& name) {
    guayaba::NodeRef<guayaba::Label> label =
        box->add_child<guayaba::Label>(name, guayaba::Vec2{0, 0});
    label->set_fit_content(true);
    label->set_anchor_left(0.0f);
    label->set_anchor_right(1.0f);
    label->set_grow_x(guayaba::Grow::Both);
    label->set_grow_y(guayaba::Grow::Both);
    label->set_text("");
}

} // namespace ui
} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_COMMON_HPP
