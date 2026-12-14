#include "SketchPanel.hpp"

#include "AppTheme.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

SketchPanel::SketchPanel(NodeRef<PanelContainer>& page) : page_ref(page) {
    NodeRef<SplitContainer> split =
        page->add_child<SplitContainer>("split", Vec2{0, 0});
    split->set_anchor_preset(AnchorPreset::FullRect);
    split->set_orientation(SplitOrientation::VerticalDivider);
    split->set_min_first(24);
    split->set_min_second(24);
    split->set_divider_width(1);
    split->set_split_ratio(0.42f);
    split->get_divider_stylebox().set_background_color(ui::palette::kBorder);

    NodeRef<VBox> left = split->add_child<VBox>("left", Vec2{0, 0});
    left->set_anchor_preset(AnchorPreset::FullRect);
    left->set_separation(0);
    left->set_content_alignment(ContentAlignment::Begin);

    sketches_title = ui::add_stretched_label(left, "title", "SKETCHES",
                                             ui::palette::kAccentCyan, 1);
    filter = ui::add_line_edit(left, "filter", "Buscar sketch...");

    tree = left->add_child<TreeView>("tree", Vec2{0, 0});
    tree->set_anchor_preset(AnchorPreset::FullRect);
    tree->set_grow_y(Grow::Both);
    ui::style_list(*tree.get());

    NodeRef<VBox> right = split->add_child<VBox>("right", Vec2{0, 0});
    right->set_anchor_preset(AnchorPreset::FullRect);
    right->set_separation(0);
    right->set_content_alignment(ContentAlignment::Begin);

    activity_title = ui::add_stretched_label(right, "activity_title",
                                             "ACTIVIDAD Y LOG", ui::palette::kAccentCyan, 1);
    selected_label = ui::add_stretched_label(right, "selected",
                                             "Sketch: (sin seleccion)", ui::palette::kText, 1);

    activity_scroll = ui::add_scroll(right, "activity");
    activity_label = activity_scroll->add_child<Label>("activity_label", Vec2{0, 0});
    activity_label->set_anchor_preset(AnchorPreset::FullRect);
    activity_label->set_fit_content(true);
    activity_label->set_text_color(ui::palette::kText);

    job_title = ui::add_stretched_label(right, "job_title", "SALIDA DEL JOB",
                                        ui::palette::kAccentCyan, 1);
    job_output_label = ui::add_stretched_label(right, "job_output",
                                               "Sin salida del job.", ui::palette::kMuted, 4);
}

void SketchPanel::apply_roles() {
    sketches_title->set_text_color(ui::palette::kAccentCyan);
    activity_title->set_text_color(ui::palette::kAccentCyan);
    job_title->set_text_color(ui::palette::kAccentCyan);
    ui::style_scroll(*activity_scroll.get());
    activity_label->set_text_color(ui::palette::kText);
    activity_label->set_background_color(ui::palette::kBackground);
    ui::style_line_edit(*filter.get());
    ui::style_list(*tree.get());
}

void SketchPanel::set_activity(const std::string& text) {
    if (auto* label = activity_label.get()) label->set_text(text);
}

void SketchPanel::scroll_activity_to_bottom() {
    if (auto* view = activity_scroll.get()) view->scroll_to_bottom();
}

void SketchPanel::set_selected_info(const std::string& text, std::uint16_t color) {
    if (auto* label = selected_label.get()) {
        label->set_text(text);
        label->set_text_color(color);
    }
}

void SketchPanel::set_job_output(const std::string& text, std::uint16_t color) {
    if (auto* label = job_output_label.get()) {
        label->set_text(text);
        label->set_text_color(color);
    }
}

} // namespace gatu
