#include "TreeView.hpp"

namespace gatu {

TreeView::TreeView(const std::string& node_name, guayaba::Vec2 node_position)
    : guayaba::ListView(node_name, node_position) {}

bool TreeView::on_gui_input(const guayaba::InputEvent& event) {
    if (event.is_key() && event.pressed && !event.ctrl && !event.alt) {
        if (event.key == guayaba::Key::RIGHT) {
            if (on_expand) on_expand();
            return true;
        }
        if (event.key == guayaba::Key::LEFT) {
            if (on_collapse) on_collapse();
            return true;
        }
    }

    return guayaba::ListView::on_gui_input(event);
}

} // namespace gatu
