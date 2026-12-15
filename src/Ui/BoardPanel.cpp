#include "BoardPanel.hpp"

#include <algorithm>
#include <cctype>

#include "AppTheme.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

namespace {

bool alias_same(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb)) return false;
    }
    return true;
}

} // namespace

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
                                         ui::palette::kText, 10);

    NodeRef<HBox> save_row = ui::add_row(left, "save_row", 1);
    save_button = ui::add_button(save_row, "save_button", "Guardar placa (F4)",
                                 ui::ButtonVariant::Primary);

    NodeRef<HBox> buttons = ui::add_row(left, "buttons", 1);
    port_button = ui::add_button(buttons, "port_button", "Elegir puerto...",
                                 ui::ButtonVariant::Accent);
    settings_button = ui::add_button(buttons, "settings_button", "Ajustes (F2)",
                                     ui::ButtonVariant::Neutral);
    hint_label = ui::add_stretched_label(
        left, "hint", "Perfiles persistentes en perfiles.ini",
        ui::palette::kMuted, 1);

    NodeRef<SplitContainer> right_split =
        split->add_child<SplitContainer>("right_split", Vec2{0, 0});
    right_split->set_anchor_preset(AnchorPreset::FullRect);
    right_split->set_orientation(SplitOrientation::HorizontalDivider);
    right_split->set_min_first(7);
    right_split->set_min_second(10);
    right_split->set_divider_width(1);
    right_split->set_split_ratio(0.38f);
    right_split->get_divider_stylebox().set_background_color(ui::palette::kBorder);

    NodeRef<VBox> saved = right_split->add_child<VBox>("saved", Vec2{0, 0});
    saved->set_anchor_preset(AnchorPreset::FullRect);
    saved->set_separation(0);
    saved->set_content_alignment(ContentAlignment::Begin);
    profile_title = ui::add_stretched_label(saved, "profiles_title", "MIS PLACAS",
                                            ui::palette::kAccentGreen, 1);
    profile_list = ui::add_list(saved, "profile_list");
    NodeRef<HBox> profile_buttons = ui::add_row(saved, "profile_buttons", 1);
    rename_button = ui::add_button(profile_buttons, "rename_profile",
                                   "Renombrar (F6)", ui::ButtonVariant::Neutral);
    delete_button = ui::add_button(profile_buttons, "delete_profile",
                                   "Eliminar (Supr)", ui::ButtonVariant::Neutral);
    profile_hint = ui::add_stretched_label(
        saved, "profile_hint", "Sin placas: F4 guarda la actual.",
        ui::palette::kMuted, 1);

    NodeRef<VBox> right = right_split->add_child<VBox>("catalog", Vec2{0, 0});
    right->set_anchor_preset(AnchorPreset::FullRect);
    right->set_separation(0);
    right->set_content_alignment(ContentAlignment::Begin);

    ui::add_stretched_label(right, "catalog_title", "CATALOGO DE PLACAS",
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
    if (auto* label = profile_title.get()) {
        label->set_text_color(ui::palette::kAccentGreen);
    }
    if (auto* label = profile_hint.get()) {
        label->set_text_color(ui::palette::kMuted);
    }
    ui::style_line_edit(*search_edit.get());
    ui::style_list(*catalog_list.get());
    ui::style_list(*profile_list.get());
    ui::style_button(*port_button.get(), ui::ButtonVariant::Accent);
    ui::style_button(*settings_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*save_button.get(), ui::ButtonVariant::Primary);
    ui::style_button(*rename_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*delete_button.get(), ui::ButtonVariant::Neutral);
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

void BoardPanel::set_profiles(const std::vector<BoardProfile>& new_profiles,
                              const std::string& active_alias,
                              const std::vector<DetectedPort>& ports) {
    std::string previous_alias;
    if (auto* list = profile_list.get()) {
        const int index = list->selected();
        if (index >= 0 && index < static_cast<int>(profiles.size())) {
            previous_alias = profiles[static_cast<std::size_t>(index)].alias;
        }
    }
    const bool active_changed = !active_alias.empty()
        ? !alias_same(active_alias, last_active_alias)
        : !last_active_alias.empty();
    last_active_alias = active_alias;

    profiles = new_profiles;
    if (auto* list = profile_list.get()) {
        std::vector<std::string> items;
        items.reserve(profiles.size());
        int selected_index = -1;
        int active_index = -1;
        for (int index = 0; index < static_cast<int>(profiles.size()); ++index) {
            const BoardProfile& profile = profiles[static_cast<std::size_t>(index)];
            const ProfilePortResolution resolution = resolve_profile_port(profile, ports);
            const bool active = !active_alias.empty()
                && alias_same(profile.alias, active_alias);
            std::string state;
            if (resolution.state == ProfilePortState::Matched) {
                state = resolution.address;
            } else if (resolution.state == ProfilePortState::Ambiguous) {
                state = "ambigua (" + std::to_string(resolution.candidates.size()) + ")";
            } else {
                state = "ausente";
            }
            const std::string model = profile.board_name.empty()
                ? profile.fqbn : profile.board_name;
            std::string item = active ? "* " : "  ";
            item += profile.alias + " · " + model + " · " + state;
            items.push_back(std::move(item));
            if (!previous_alias.empty() && alias_same(profile.alias, previous_alias)) {
                selected_index = index;
            }
            if (active) active_index = index;
        }
        if (active_changed && active_index >= 0) selected_index = active_index;
        list->set_items(std::move(items));
        list->clear_item_colors();
        for (int index = 0; index < static_cast<int>(profiles.size()); ++index) {
            const BoardProfile& profile = profiles[static_cast<std::size_t>(index)];
            const bool active = !active_alias.empty()
                && alias_same(profile.alias, active_alias);
            const ProfilePortResolution resolution = resolve_profile_port(profile, ports);
            std::uint16_t color = ui::palette::kText;
            if (active) color = ui::palette::kAccentGreen;
            else if (resolution.state == ProfilePortState::Ambiguous) color = ui::palette::kWarning;
            else if (resolution.state == ProfilePortState::NotFound) color = ui::palette::kMuted;
            list->set_item_color(index, color);
        }
        if (selected_index >= 0) list->set_selected(selected_index);
        else if (active_index >= 0) list->set_selected(active_index);
        else if (!profiles.empty()) list->set_selected(0);
    }

    if (auto* hint = profile_hint.get()) {
        if (profiles.empty()) {
            hint->set_text("Sin placas: F4 guarda la actual.");
        } else {
            const std::string text = std::to_string(profiles.size())
                + " guardada(s)  ·  Enter aplica";
            hint->set_text(ui::truncate_text(text, 40));
        }
    }
}

const BoardProfile* BoardPanel::selected_profile() const {
    const auto* list = profile_list.get();
    if (list == nullptr) return nullptr;
    const int index = list->selected();
    if (index < 0 || index >= static_cast<int>(profiles.size())) return nullptr;
    return &profiles[static_cast<std::size_t>(index)];
}

} // namespace gatu
