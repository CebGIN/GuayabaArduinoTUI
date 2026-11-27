#ifndef GUAYABA_ARDUINO_TUI_TREEVIEW_HPP
#define GUAYABA_ARDUINO_TUI_TREEVIEW_HPP

#include <functional>
#include <string>

#include <guayaba/Guayaba.hpp>

namespace gatu {

/*
    A ListView that knows two extra keys: RIGHT expands the selected row and LEFT
    collapses it (or jumps to the parent when there is nothing to collapse).

    Everything else - arrows, page keys, mouse selection, the item_activated
    signal on Enter/double click - stays ListView's. It is a thin subclass on
    purpose: the engine has no tree widget and does not need one.
*/
class TreeView : public guayaba::ListView {
public:
    explicit TreeView(const std::string& node_name = "TreeView",
                      guayaba::Vec2 node_position = {0, 0});

    std::function<void()> on_expand;
    std::function<void()> on_collapse;

protected:
    bool on_gui_input(const guayaba::InputEvent& event) override;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_TREEVIEW_HPP
