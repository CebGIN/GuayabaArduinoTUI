#ifndef GUAYABA_ARDUINO_TUI_UI_COMMON_HPP
#define GUAYABA_ARDUINO_TUI_UI_COMMON_HPP

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <guayaba/Core/Utf8.hpp>
#include <guayaba/Guayaba.hpp>

#include "AppTheme.hpp"

namespace gatu {
namespace ui {

inline constexpr int SERIAL_BAUDIOS[] = {
    300, 1200, 2400, 4800, 9600, 19200, 38400, 57600,
    115200, 230400, 460800, 576000, 921600,
};

inline constexpr int MIN_BAUD = 1;
inline constexpr int MAX_BAUD = 4000000;

inline std::string truncate_text(const std::string& text, int width) {
    if (width <= 0) return {};
    if (guayaba::text_width(text) <= width) return text;
    if (width <= 3) return std::string(static_cast<std::size_t>(width), '.');

    const int keep = width - 3;
    std::string out;
    std::size_t index = 0;
    int copied = 0;
    while (index < text.size() && copied < keep) {
        const std::size_t start = index;
        char32_t codepoint = 0;
        index += guayaba::decode_utf8(text, index, codepoint);
        out.append(text, start, index - start);
        ++copied;
    }
    out += "...";
    return out;
}

inline std::string truncate_lines(const std::string& text, int width) {
    std::string out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);
        const std::string line = end == std::string::npos
            ? text.substr(start)
            : text.substr(start, end - start);
        if (!out.empty()) out += '\n';
        out += truncate_text(line, width);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return out;
}

inline std::string tail_lines(const std::string& text, int count) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);
        std::string line = end == std::string::npos
            ? text.substr(start)
            : text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!(line.empty() && end == std::string::npos && start == text.size())) {
            lines.push_back(std::move(line));
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (lines.empty()) return {};
    const int from = std::max(0, static_cast<int>(lines.size()) - count);
    std::string out;
    for (int index = from; index < static_cast<int>(lines.size()); ++index) {
        if (!out.empty()) out += '\n';
        out += lines[static_cast<std::size_t>(index)];
    }
    return out;
}

inline guayaba::NodeRef<guayaba::Label> add_stretched_label(
    guayaba::NodeRef<guayaba::VBox>& parent, const std::string& name,
    const std::string& text = {}, std::uint16_t color = palette::kText,
    int height = 1, bool clip = true) {
    guayaba::NodeRef<guayaba::Label> label =
        parent->add_child<guayaba::Label>(name, guayaba::Vec2{0, 0});
    label->set_anchor_left(0.0f);
    label->set_anchor_right(1.0f);
    label->set_grow_x(guayaba::Grow::Both);
    label->set_custom_minimum_size({0, height});
    if (clip) label->set_clip_children(true);
    label->set_text(text);
    label->set_text_color(color);
    return label;
}

inline guayaba::NodeRef<guayaba::HBox> add_row(guayaba::NodeRef<guayaba::VBox>& parent,
                                               const std::string& name,
                                               int separation = 1) {
    guayaba::NodeRef<guayaba::HBox> row =
        parent->add_child<guayaba::HBox>(name, guayaba::Vec2{0, 0});
    row->set_anchor_left(0.0f);
    row->set_anchor_right(1.0f);
    row->set_grow_x(guayaba::Grow::Both);
    row->set_separation(separation);
    row->set_content_alignment(guayaba::ContentAlignment::Begin);
    return row;
}

inline void center_in_row(guayaba::Control& control) {
    control.set_anchor_left(0.0f);
    control.set_anchor_right(0.0f);
    control.set_anchor_top(0.5f);
    control.set_anchor_bottom(0.5f);
    control.set_grow_x(guayaba::Grow::None);
    control.set_grow_y(guayaba::Grow::None);
}

inline guayaba::NodeRef<guayaba::Button> add_button(
    guayaba::NodeRef<guayaba::HBox>& row, const std::string& name,
    const std::string& text, ButtonVariant variant,
    bool center_vertically = false) {
    guayaba::NodeRef<guayaba::Button> button =
        row->add_child<guayaba::Button>(name, guayaba::Vec2{0, 0});
    button->set_anchor_preset(guayaba::AnchorPreset::TopLeft);
    if (center_vertically) center_in_row(*button.get());
    button->set_text(text);
    style_button(*button.get(), variant);
    return button;
}

inline guayaba::NodeRef<guayaba::LineEdit> add_line_edit(
    guayaba::NodeRef<guayaba::VBox>& parent, const std::string& name,
    const std::string& placeholder = {}) {
    guayaba::NodeRef<guayaba::LineEdit> edit =
        parent->add_child<guayaba::LineEdit>(name, guayaba::Vec2{0, 0});
    edit->set_anchor_left(0.0f);
    edit->set_anchor_right(1.0f);
    edit->set_grow_x(guayaba::Grow::Both);
    edit->set_placeholder(placeholder);
    style_line_edit(*edit.get());
    return edit;
}

inline guayaba::NodeRef<guayaba::ListView> add_list(
    guayaba::NodeRef<guayaba::VBox>& parent, const std::string& name) {
    guayaba::NodeRef<guayaba::ListView> list =
        parent->add_child<guayaba::ListView>(name, guayaba::Vec2{0, 0});
    list->set_anchor_preset(guayaba::AnchorPreset::FullRect);
    list->set_grow_y(guayaba::Grow::Both);
    style_list(*list.get());
    return list;
}

inline guayaba::NodeRef<guayaba::ScrollView> add_scroll(
    guayaba::NodeRef<guayaba::VBox>& parent, const std::string& name) {
    guayaba::NodeRef<guayaba::ScrollView> view =
        parent->add_child<guayaba::ScrollView>(name, guayaba::Vec2{0, 0});
    view->set_anchor_preset(guayaba::AnchorPreset::FullRect);
    view->set_grow_y(guayaba::Grow::Both);
    style_scroll(*view.get());
    return view;
}

// Fondo opaco del modal: llena la pantalla y no lo toca apply_theme().
class ModalBackdrop : public guayaba::PanelContainer {
public:
    explicit ModalBackdrop(const std::string& name)
        : guayaba::PanelContainer(name, guayaba::Vec2{0, 0}) {
        set_anchor_preset(guayaba::AnchorPreset::FullRect);
        set_clip_children(true);
        guayaba::StyleBox& box = get_stylebox();
        box.set_background_color(palette::kBackground);
        box.set_no_border();
        box.set_content_margin(0, 0, 0, 0);
    }

    void apply_theme(const guayaba::Theme&) override {}
};

struct DialogLayout {
    std::unique_ptr<ModalBackdrop> root;
    guayaba::NodeRef<guayaba::PanelContainer> panel;
    guayaba::NodeRef<guayaba::VBox> body;
};

// Dialogo modal centrado sobre un fondo opaco; los anchors son proporciones de
// la pantalla para que se adapte a 80x24 y terminales mayores.
inline DialogLayout make_dialog(const std::string& name, float left, float right,
                                float top, float bottom) {
    DialogLayout layout;
    layout.root = std::make_unique<ModalBackdrop>(name + "_backdrop");

    guayaba::NodeRef<guayaba::PanelContainer> panel =
        layout.root->add_child<guayaba::PanelContainer>(name, guayaba::Vec2{0, 0});
    panel->set_anchor_left(left);
    panel->set_anchor_right(right);
    panel->set_anchor_top(top);
    panel->set_anchor_bottom(bottom);
    panel->set_grow_x(guayaba::Grow::Both);
    panel->set_grow_y(guayaba::Grow::Both);
    panel->set_clip_children(true);
    layout.panel = panel;

    guayaba::NodeRef<guayaba::VBox> body =
        panel->add_child<guayaba::VBox>("body", guayaba::Vec2{0, 0});
    body->set_anchor_preset(guayaba::AnchorPreset::FullRect);
    body->set_separation(0);
    body->set_content_alignment(guayaba::ContentAlignment::Begin);
    layout.body = body;
    return layout;
}

// Script minimo para las teclas que no consume ningun control dentro de un
// overlay modal (Tab, atajos propios del overlay, etc.).
class OverlayKeyScript : public guayaba::Script<guayaba::Node> {
public:
    using Handler = std::function<bool(const guayaba::InputEvent&)>;

    explicit OverlayKeyScript(Handler handler) : handler(std::move(handler)) {}

    bool on_input(const guayaba::InputEvent& event) override {
        return handler ? handler(event) : false;
    }

private:
    Handler handler;
};

} // namespace ui
} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_COMMON_HPP
