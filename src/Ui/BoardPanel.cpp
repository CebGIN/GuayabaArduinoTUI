#include "BoardPanel.hpp"

#include "AppTheme.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

BoardPanel::BoardPanel(NodeRef<PanelContainer>& page) {
    NodeRef<SplitContainer> split =
        page->add_child<SplitContainer>("split", Vec2{0, 0});
    split->set_anchor_preset(AnchorPreset::FullRect);
    split->set_orientation(SplitOrientation::VerticalDivider);
    split->set_min_first(26);
    split->set_min_second(30);
    split->set_divider_width(1);
    split->set_split_ratio(0.46f);
    split->get_divider_stylebox().set_background_color(ui::palette::kBorder);

    NodeRef<VBox> left = split->add_child<VBox>("left", Vec2{0, 0});
    left->set_anchor_preset(AnchorPreset::FullRect);
    left->set_separation(0);
    left->set_content_alignment(ContentAlignment::Begin);

    ui::add_stretched_label(left, "title", "PLACA Y PUERTO",
                            ui::palette::kAccentCyan, 1);
    info_label = ui::add_stretched_label(left, "info", "Buscando placa...",
                                         ui::palette::kText, 9);

    NodeRef<HBox> buttons = ui::add_row(left, "buttons", 1);
    port_button = ui::add_button(buttons, "port_button", "Elegir puerto...",
                                 ui::ButtonVariant::Accent);
    settings_button = ui::add_button(buttons, "settings_button", "Ajustes (F2)",
                                     ui::ButtonVariant::Neutral);
    hint_label = ui::add_stretched_label(
        left, "hint", "Sesion: no persiste en config.ini", ui::palette::kMuted, 1);

    NodeRef<VBox> right = split->add_child<VBox>("right", Vec2{0, 0});
    right->set_anchor_preset(AnchorPreset::FullRect);
    right->set_separation(0);
    right->set_content_alignment(ContentAlignment::Begin);

    ui::add_stretched_label(right, "title", "FQBN Y CATALOGO DE PLACAS",
                            ui::palette::kAccentCyan, 1);
    mode_label = ui::add_stretched_label(right, "mode", "FQBN: automatico",
                                         ui::palette::kText, 1);
    search_edit = ui::add_line_edit(right, "search", "Buscar placa o FQBN...");
    catalog_status = ui::add_stretched_label(right, "catalog_status", "",
                                             ui::palette::kMuted, 1);
    catalog_list = ui::add_list(right, "catalog");

    NodeRef<HBox> fqbn_buttons = ui::add_row(right, "fqbn_buttons", 1);
    auto_button = ui::add_button(fqbn_buttons, "auto_button", "Usar auto",
                                 ui::ButtonVariant::Neutral);
    custom_button = ui::add_button(fqbn_buttons, "custom_button",
                                   "FQBN personalizado...", ui::ButtonVariant::Neutral);
}

void BoardPanel::apply_roles() {
    if (auto* label = info_label.get()) {
        label->set_text_color(ui::palette::kText);
    }
    ui::style_line_edit(*search_edit.get());
    ui::style_list(*catalog_list.get());
    ui::style_button(*port_button.get(), ui::ButtonVariant::Accent);
    ui::style_button(*settings_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*auto_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*custom_button.get(), ui::ButtonVariant::Neutral);
    if (auto* label = hint_label.get()) label->set_text_color(ui::palette::kMuted);
}

void BoardPanel::set_info(const std::string& text, std::uint16_t color) {
    if (auto* label = info_label.get()) {
        label->set_text(text);
        label->set_text_color(color);
    }
}

void BoardPanel::set_mode(const std::string& text, std::uint16_t color) {
    if (auto* label = mode_label.get()) {
        label->set_text(text);
        label->set_text_color(color);
    }
}

void BoardPanel::set_catalog_status(const std::string& text, std::uint16_t color) {
    if (auto* label = catalog_status.get()) {
        label->set_text(text);
        label->set_text_color(color);
    }
}

void BoardPanel::set_catalog_entries(const std::vector<BoardEntry>& new_entries,
                                     const std::string& active_fqbn) {
    std::string previous_fqbn;
    if (auto* list = catalog_list.get()) {
        const int index = list->selected();
        if (index >= 0 && index < static_cast<int>(entries.size())) {
            previous_fqbn = entries[static_cast<std::size_t>(index)].fqbn;
        }
    }

    entries = new_entries;
    if (auto* list = catalog_list.get()) {
        std::vector<std::string> items;
        items.reserve(entries.size());
        int active_index = -1;
        int previous_index = -1;
        for (int index = 0; index < static_cast<int>(entries.size()); ++index) {
            const BoardEntry& entry = entries[static_cast<std::size_t>(index)];
            std::string item;
            item += entry.preset ? "★ " : "  ";
            item += entry.name;
            item += "  [" + entry.fqbn + "]";
            items.push_back(std::move(item));
            if (!active_fqbn.empty() && entry.fqbn == active_fqbn) active_index = index;
            if (!previous_fqbn.empty() && entry.fqbn == previous_fqbn) previous_index = index;
        }
        list->set_items(std::move(items));
        list->clear_item_colors();
        for (int index = 0; index < static_cast<int>(entries.size()); ++index) {
            const BoardEntry& entry = entries[static_cast<std::size_t>(index)];
            const bool active = !active_fqbn.empty() && entry.fqbn == active_fqbn;
            const std::uint16_t color = active
                ? ui::palette::kAccentGreen
                : (entry.preset ? ui::palette::kAccentCyan : ui::palette::kText);
            list->set_item_color(index, color);
        }
        if (previous_index >= 0) list->set_selected(previous_index);
        else if (active_index >= 0) list->set_selected(active_index);
        else if (!entries.empty() && list->selected() < 0) list->set_selected(0);
    }
}

const BoardEntry* BoardPanel::selected_entry() const {
    const auto* list = catalog_list.get();
    if (list == nullptr) return nullptr;
    const int index = list->selected();
    if (index < 0 || index >= static_cast<int>(entries.size())) return nullptr;
    return &entries[static_cast<std::size_t>(index)];
}

} // namespace gatu
