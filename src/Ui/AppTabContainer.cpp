#include "AppTabContainer.hpp"

#include <algorithm>

#include <guayaba/Core/Utf8.hpp>

#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

AppTabContainer::AppTabContainer(const std::string& node_name, Vec2 node_position)
    : TabContainer(node_name, node_position) {}

void AppTabContainer::on_draw(ConsoleRenderer& renderer, const Rect& clip) {
    const int count = get_tab_count();
    const int current = get_current_tab();
    const Rect box = get_rect();
    const int bar = std::clamp(get_tab_bar_height(), 0, box.size.y);

    if (count > 0 && bar > 0 && box.size.x > 0) {
        renderer.fill_rect(Rect{box.pos, Vec2{box.size.x, bar}}, L' ',
                           ui::palette::kText, ui::palette::kBackground, clip);

        int x = box.pos.x;
        const int right = box.pos.x + box.size.x;
        for (int index = 0; index < count; ++index) {
            const int remaining = right - x;
            if (remaining <= 0) break;

            const std::string& title = get_tab_title(index);
            const int natural = std::max(1, text_width(title));
            const int width = std::min(natural, remaining);
            const Rect slot{Vec2{x, box.pos.y}, Vec2{width, bar}};
            const bool active = index == current;
            const std::uint16_t fg = active ? ui::palette::kSelectionText
                                            : ui::palette::kText;
            const std::uint16_t bg = active ? ui::palette::kSelectionBackground
                                            : ui::palette::kBackground;

            renderer.fill_rect(slot, L' ', fg, bg, clip);
            const std::string label = ui::truncate_text(title, width);
            if (!label.empty()) {
                renderer.put_text(slot.pos, {label}, fg, bg, clip);
            }

            x += width;
            if (index + 1 < count) x += get_tab_separation();
        }
    }

    Control::on_draw(renderer, clip);
}

} // namespace gatu
