#include "AppTheme.hpp"

#include <utility>

namespace gatu {
namespace ui {

namespace {

guayaba::StyleBox make_box(bool bordered, int border_width, int radius,
                           std::uint16_t border_color,
                           int margin_left, int margin_top, int margin_right,
                           int margin_bottom) {
    guayaba::StyleBox box;
    box.set_background_color(palette::kBackground);
    if (bordered) {
        box.set_border_style(guayaba::StyleBorder::ROUNDED);
        box.set_border_width(border_width);
        box.set_corner_radius(radius);
        box.set_border_color(border_color);
    } else {
        box.set_no_border();
    }
    box.set_content_margin(margin_left, margin_top, margin_right, margin_bottom);
    return box;
}

void set_button_state(guayaba::Button& button, guayaba::ButtonState state,
                      std::uint16_t background, std::uint16_t foreground) {
    guayaba::StyleBox& box = button.get_stylebox(state);
    box = make_box(false, 0, 0, 0, 1, 0, 1, 0);
    box.set_background_color(background);
    button.set_text_color(state, foreground);
}

} // namespace

guayaba::Theme& terminal_theme() {
    static guayaba::Theme theme;
    static bool configured = false;
    if (configured) return theme;
    configured = true;

    // Paneles: fondo oscuro, borde redondeado discreto, margen horizontal.
    theme.set_style("panel", make_box(true, 1, 1, palette::kBorder, 1, 0, 1, 0));
    theme.set_style("label", make_box(false, 0, 0, 0, 0, 0, 0, 0));

    // Botones: bandas compactas de una fila; el rol afina color en style_button.
    guayaba::StyleBox normal = make_box(false, 0, 0, 0, 1, 0, 1, 0);
    normal.set_background_color(palette::kMuted);
    theme.set_style("button.normal", normal);
    guayaba::StyleBox hover = normal;
    hover.set_background_color(palette::kAccentCyan);
    theme.set_style("button.hover", hover);
    guayaba::StyleBox pressed = hover;
    theme.set_style("button.pressed", pressed);
    guayaba::StyleBox disabled = make_box(false, 0, 0, 0, 1, 0, 1, 0);
    disabled.set_background_color(palette::kBackground);
    theme.set_style("button.disabled", disabled);

    guayaba::StyleBox line_edit = make_box(false, 0, 0, 0, 1, 0, 1, 0);
    line_edit.set_background_color(palette::kMuted);
    theme.set_style("line_edit", line_edit);
    theme.set_style("list_view", make_box(true, 1, 1, palette::kBorder, 1, 0, 1, 0));
    theme.set_style("progress_bar", make_box(true, 1, 1, palette::kBorder, 0, 0, 0, 0));
    theme.set_style("check_box", make_box(false, 0, 0, 0, 0, 0, 0, 0));
    theme.set_style("spin_box", make_box(true, 1, 1, palette::kBorder, 1, 0, 2, 0));
    theme.set_style("split_container", make_box(false, 0, 0, 0, 0, 0, 0, 0));
    theme.set_style("split_container.divider", make_box(false, 0, 0, 0, 0, 0, 0, 0));
    guayaba::StyleBox divider;
    divider.set_background_color(palette::kBorder);
    theme.set_style("split_container.divider", divider);
    theme.set_style("spinner", make_box(false, 0, 0, 0, 0, 0, 0, 0));

    theme.set_color("text.primary", palette::kTextBright);
    theme.set_color("text.secondary", palette::kText);
    theme.set_color("text.disabled", palette::kMuted);
    theme.set_color("selection.background", palette::kSelectionBackground);
    theme.set_color("selection.text", palette::kSelectionText);
    theme.set_color("progress_bar.fill", palette::kAccentGreen);
    theme.set_color("progress_bar.background", palette::kMuted);
    theme.set_color("progress_bar.text", palette::kTextBright);

    return theme;
}

void apply_terminal_theme(guayaba::Node& root) {
    guayaba::apply_theme(root, terminal_theme());
}

void style_root_panel(guayaba::PanelContainer& panel) {
    panel.set_stylebox(make_box(false, 0, 0, 0, 1, 0, 1, 0));
}

void style_page_panel(guayaba::PanelContainer& panel) {
    panel.set_stylebox(make_box(true, 1, 1, palette::kBorder, 1, 0, 1, 0));
}

void style_dialog_panel(guayaba::PanelContainer& panel) {
    panel.set_stylebox(make_box(true, 1, 1, palette::kAccentCyan, 1, 1, 1, 1));
}

void style_button(guayaba::Button& button, ButtonVariant variant) {
    switch (variant) {
        case ButtonVariant::Primary:
            set_button_state(button, guayaba::ButtonState::Normal,
                             palette::kGreen, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Hover,
                             palette::kAccentGreen, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Pressed,
                             palette::kAccentGreen, palette::kBackground);
            break;
        case ButtonVariant::Accent:
            set_button_state(button, guayaba::ButtonState::Normal,
                             palette::kCyan, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Hover,
                             palette::kAccentCyan, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Pressed,
                             palette::kAccentCyan, palette::kBackground);
            break;
        case ButtonVariant::Danger:
            set_button_state(button, guayaba::ButtonState::Normal,
                             palette::kRed, palette::kTextBright);
            set_button_state(button, guayaba::ButtonState::Hover,
                             palette::kError, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Pressed,
                             palette::kError, palette::kBackground);
            break;
        case ButtonVariant::Neutral:
            set_button_state(button, guayaba::ButtonState::Normal,
                             palette::kMuted, palette::kTextBright);
            set_button_state(button, guayaba::ButtonState::Hover,
                             palette::kTextBright, palette::kBackground);
            set_button_state(button, guayaba::ButtonState::Pressed,
                             palette::kTextBright, palette::kBackground);
            break;
    }
    set_button_state(button, guayaba::ButtonState::Disabled,
                     palette::kBackground, palette::kMuted);
}

void style_scroll(guayaba::ScrollView& view) {
    view.get_stylebox() = make_box(true, 1, 1, palette::kBorder, 1, 0, 1, 0);
    view.get_stylebox().set_background_color(palette::kBackground);
    view.get_track_stylebox().set_background_color(palette::kBorder);
    view.get_handle_stylebox().set_background_color(palette::kAccentCyan);
}

void style_line_edit(guayaba::LineEdit& edit) {
    guayaba::StyleBox box = make_box(false, 0, 0, 0, 1, 0, 1, 0);
    box.set_background_color(palette::kMuted);
    edit.set_stylebox(box);
    edit.set_text_color(palette::kTextBright);
    edit.set_placeholder_color(palette::kText);
    edit.set_background_color(palette::kMuted);
}

void style_list(guayaba::ListView& list) {
    list.set_stylebox(make_box(true, 1, 1, palette::kBorder, 1, 0, 1, 0));
    list.set_text_color(palette::kText);
    list.set_selection_background_color(palette::kSelectionBackground);
    list.set_selection_text_color(palette::kSelectionText);
}

} // namespace ui
} // namespace gatu
