#include "ProblemsPanel.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

#include <guayaba/Guayaba.hpp>

#include "AppState.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

namespace {

std::string usage_bar(long used, long maximum, int width = 10) {
    if (used < 0 || maximum <= 0) return std::string(static_cast<std::size_t>(width), ' ');
    const double fraction = std::min(1.0, static_cast<double>(used) / maximum);
    int filled = static_cast<int>(fraction * width + 0.5);
    filled = std::clamp(filled, 0, width);

    std::string bar;
    for (int index = 0; index < width; ++index) {
        bar += index < filled ? "█" : "░";
    }
    return bar;
}

const char* memory_color(long used, long maximum) {
    if (used < 0 || maximum <= 0) return "BRIGHT_BLACK";
    const double fraction = static_cast<double>(used) / maximum;
    if (fraction >= 0.90) return "BRIGHT_RED";
    if (fraction >= 0.75) return "BRIGHT_YELLOW";
    return "BRIGHT_GREEN";
}

} // namespace

ProblemsPanel::ProblemsPanel(Callbacks callbacks) : callbacks(std::move(callbacks)) {}

void ProblemsPanel::build_memory_widgets(NodeRef<VBox>& right_column) {
    auto add_memory_label = [&](const std::string& name) {
        NodeRef<Label> label = right_column->add_child<Label>(name, Vec2{0, 0});
        label->set_fit_content(true);
        label->set_anchor_left(0.0f);
        label->set_anchor_right(1.0f);
        label->set_grow_x(Grow::Both);
        label->set_visible(false);
    };
    add_memory_label("flash");
    add_memory_label("ram");
}

void ProblemsPanel::build_problem_list(NodeRef<VBox>& right_column) {
    NodeRef<ListView> problems = right_column->add_child<ListView>("problems", Vec2{0, 0});
    problems->set_anchor_preset(AnchorPreset::FullRect);
    problems->set_grow_y(Grow::Both);
    problems->set_visible(false);
    ui::style_list(*problems.get());
}

void ProblemsPanel::bind(Node& root) {
    flash_label = root.get_node<Label>("bg/main/split/right/rightbox/flash");
    ram_label = root.get_node<Label>("bg/main/split/right/rightbox/ram");
    activity_title = root.get_node<Label>("bg/main/split/right/rightbox/activity_title");
    activity_scroll = root.get_node<ScrollView>("bg/main/split/right/rightbox/activity");
    problems = root.get_node<ListView>("bg/main/split/right/rightbox/problems");
}

bool ProblemsPanel::list_is_focused() const {
    auto* list = problems.get();
    return list != nullptr && list->is_focused();
}

bool ProblemsPanel::focus_if_visible() {
    if (!problems_visible) return false;
    auto* list = problems.get();
    if (list == nullptr) return false;
    list->grab_focus();
    return true;
}

void ProblemsPanel::reset_for_job() {
    diagnostics.clear();
    last_report = BuildReport{};
    rebuild_problem_items();
    update_memory_labels(MemoryUse{});
    set_problems_visible(false);
    update_activity_title();
}

void ProblemsPanel::update_activity_title() {
    if (auto* label = activity_title.get()) {
        if (problems_visible) {
            const int errors = last_report.error_count();
            const int warnings = last_report.warning_count();
            label->set_text("PROBLEMAS  " + std::to_string(errors) + " errores, "
                            + std::to_string(warnings) + " avisos  · p actividad");
            label->set_text_color("BRIGHT_RED");
        } else {
            std::string text = "ACTIVIDAD";
            if (!diagnostics.empty()) {
                text += " · p problemas (" + std::to_string(diagnostics.size())
                    + ")";
            }
            label->set_text(text);
            label->set_text_color("BRIGHT_YELLOW");
        }
    }
}

void ProblemsPanel::set_problems_visible(bool visible) {
    const bool had_problem_focus = problems.get() != nullptr
        && problems->is_focused();
    problems_visible = visible && !diagnostics.empty();
    if (auto* view = activity_scroll.get()) view->set_visible(!problems_visible);
    if (auto* list = problems.get()) list->set_visible(problems_visible);
    update_activity_title();

    if (!problems_visible && had_problem_focus) {
        callbacks.focus_tree();
    }
}

void ProblemsPanel::toggle_problems() {
    if (problems_visible) {
        set_problems_visible(false);
        callbacks.focus_tree();
        return;
    }
    if (diagnostics.empty()) {
        callbacks.log_line("[info] no hay problemas todavia");
        return;
    }
    set_problems_visible(true);
    if (auto* list = problems.get()) list->grab_focus();
}

void ProblemsPanel::rebuild_problem_items() {
    std::vector<std::string> items;
    items.reserve(diagnostics.size());
    for (const Diagnostic& item : diagnostics) {
        const char* icon = item.severity == DiagnosticSeverity::Error
            ? "✖ "
            : (item.severity == DiagnosticSeverity::Warning ? "! " : "· ");
        items.push_back(std::string(icon) + callbacks.relative_display(item.file) + ":"
                        + std::to_string(item.line) + "  " + item.message);
    }

    if (auto* list = problems.get()) {
        list->set_items(std::move(items));
        if (!diagnostics.empty() && list->selected() < 0) list->set_selected(0);
        for (int index = 0; index < static_cast<int>(diagnostics.size()); ++index) {
            const Diagnostic& item = diagnostics[static_cast<std::size_t>(index)];
            list->set_item_color(
                index, Color::from_name(item.severity == DiagnosticSeverity::Error
                                            ? "BRIGHT_RED"
                                            : (item.severity == DiagnosticSeverity::Warning
                                                   ? "BRIGHT_YELLOW"
                                                   : "BRIGHT_BLACK")));
        }
    }
}

void ProblemsPanel::on_problem_activated(int index) {
    if (index < 0 || index >= static_cast<int>(diagnostics.size())) return;
    const Diagnostic item = diagnostics[static_cast<std::size_t>(index)];

    if (fs::exists(item.file)) {
        std::error_code code;
        if (fs::is_regular_file(item.file, code) && !code) {
            if (callbacks.is_within_root(item.file)) callbacks.select_in_tree(item.file);
            callbacks.open_in_editor(item.file, item.line);
            return;
        }
    }

    callbacks.log_line("[!] no encuentro " + item.file.string());
}

void ProblemsPanel::update_memory_labels(const MemoryUse& memory) {
    if (!memory.known || memory.flash_used < 0) {
        if (auto* label = flash_label.get()) label->set_visible(false);
        if (auto* label = ram_label.get()) label->set_visible(false);
        return;
    }

    if (auto* label = flash_label.get()) {
        std::ostringstream text;
        text << "FLASH  [" << usage_bar(memory.flash_used, memory.flash_max) << "]  "
             << memory.flash_used << "/" << memory.flash_max << " B";
        if (memory.flash_max > 0) {
            text << "  "
                 << static_cast<int>(100.0 * memory.flash_used / memory.flash_max + 0.5)
                 << "%";
        }
        label->set_text(text.str());
        label->set_text_color(memory_color(memory.flash_used, memory.flash_max));
        label->set_visible(true);
    }

    if (memory.ram_used >= 0) {
        if (auto* label = ram_label.get()) {
            std::ostringstream text;
            text << "RAM    [" << usage_bar(memory.ram_used, memory.ram_max) << "]  "
                 << memory.ram_used << "/" << memory.ram_max << " B";
            if (memory.ram_max > 0) {
                text << "  "
                     << static_cast<int>(100.0 * memory.ram_used / memory.ram_max + 0.5)
                     << "%";
            }
            label->set_text(text.str());
            label->set_text_color(memory_color(memory.ram_used, memory.ram_max));
            label->set_visible(true);
        }
    } else if (auto* label = ram_label.get()) {
        label->set_visible(false);
    }
}

void ProblemsPanel::apply_build_report(const JobInfo& job) {
    last_report = parse_build_output(job.log, job.prepared_dir, job.source_path);
    diagnostics = last_report.diagnostics;
    rebuild_problem_items();
    update_memory_labels(last_report.memory);

    if (job.state == JobState::Failed && !diagnostics.empty()) {
        set_problems_visible(true);
        if (auto* list = problems.get()) list->grab_focus();
    } else {
        set_problems_visible(false);
    }
    update_activity_title();
}

} // namespace gatu
