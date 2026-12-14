#include "ProblemsPanel.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

#include "AppState.hpp"
#include "AppTheme.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

namespace {

std::string usage_bar(long used, long maximum, int width = 10) {
    if (used < 0 || maximum <= 0) return std::string(static_cast<std::size_t>(width), '-');
    const double fraction = std::min(1.0, static_cast<double>(used) / maximum);
    int filled = static_cast<int>(fraction * width + 0.5);
    filled = std::clamp(filled, 0, width);

    std::string bar;
    for (int index = 0; index < width; ++index) {
        bar += index < filled ? "█" : "░";
    }
    return bar;
}

std::uint16_t memory_color(long used, long maximum) {
    if (used < 0 || maximum <= 0) return ui::palette::kMuted;
    const double fraction = static_cast<double>(used) / maximum;
    if (fraction >= 0.90) return ui::palette::kError;
    if (fraction >= 0.75) return ui::palette::kWarning;
    return ui::palette::kAccentGreen;
}

std::string percentage_text(double percent, long used, long maximum) {
    if (percent >= 0.0) {
        return std::to_string(static_cast<int>(percent + 0.5)) + "%";
    }
    if (used >= 0 && maximum > 0) {
        return std::to_string(static_cast<int>(100.0 * used / maximum + 0.5)) + "%";
    }
    return "?%";
}

std::string format_duration(double seconds) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << seconds << " s";
    return out.str();
}

} // namespace

ProblemsPanel::ProblemsPanel(Callbacks callbacks) : callbacks(std::move(callbacks)) {}

void ProblemsPanel::build(NodeRef<PanelContainer>& page) {
    NodeRef<VBox> column = page->add_child<VBox>("column", Vec2{0, 0});
    column->set_anchor_preset(AnchorPreset::FullRect);
    column->set_separation(0);
    column->set_content_alignment(ContentAlignment::Begin);

    status_label = ui::add_stretched_label(
        column, "status", "Sin compilaciones todavia. Pulsa c para compilar.",
        ui::palette::kMuted, 1);
    flash_label = ui::add_stretched_label(column, "flash", "FLASH  --",
                                          ui::palette::kMuted, 1);
    ram_label = ui::add_stretched_label(column, "ram", "RAM    --",
                                        ui::palette::kMuted, 1);

    problems = ui::add_list(column, "problems");
    problems->set_visible(false);

    empty_label = ui::add_stretched_label(
        column, "empty", "Sin problemas: compila un sketch para ver diagnosticos.",
        ui::palette::kMuted, 1);
    empty_label->set_visible(true);

    if (auto* list = problems.get()) {
        list->connect_signal<int>("item_activated", [this](int index) {
            on_problem_activated(index);
        });
    }
}

void ProblemsPanel::apply_roles() {
    ui::style_list(*problems.get());
    if (auto* label = flash_label.get()) label->set_text_color(ui::palette::kMuted);
    if (auto* label = ram_label.get()) label->set_text_color(ui::palette::kMuted);
}

bool ProblemsPanel::list_is_focused() const {
    auto* list = problems.get();
    return list != nullptr && list->is_focused();
}

bool ProblemsPanel::focus_if_visible() {
    auto* list = problems.get();
    if (list == nullptr || !list->is_visible()) return false;
    list->grab_focus();
    return true;
}

void ProblemsPanel::set_empty_message(const std::string& text, std::uint16_t color) {
    if (auto* label = empty_label.get()) {
        label->set_text(ui::truncate_text(text, 74));
        label->set_text_color(color);
    }
}

void ProblemsPanel::reset_for_job() {
    diagnostics.clear();
    rebuild_problem_items();
    if (auto* list = problems.get()) list->set_visible(false);
    if (auto* label = empty_label.get()) label->set_visible(true);
    set_empty_message("Compilando... los resultados apareceran al terminar.",
                      ui::palette::kWarning);
    if (auto* label = status_label.get()) {
        label->set_text("Trabajo en curso...");
        label->set_text_color(ui::palette::kWarning);
    }
    if (auto* label = flash_label.get()) {
        label->set_text("FLASH  [----------]  --");
        label->set_text_color(ui::palette::kMuted);
    }
    if (auto* label = ram_label.get()) {
        label->set_text("RAM    [----------]  --");
        label->set_text_color(ui::palette::kMuted);
    }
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
        list->clear_item_colors();
        if (!diagnostics.empty() && list->selected() < 0) list->set_selected(0);
        for (int index = 0; index < static_cast<int>(diagnostics.size()); ++index) {
            const Diagnostic& item = diagnostics[static_cast<std::size_t>(index)];
            list->set_item_color(
                index, item.severity == DiagnosticSeverity::Error
                           ? ui::palette::kError
                           : (item.severity == DiagnosticSeverity::Warning
                                  ? ui::palette::kWarning
                                  : ui::palette::kMuted));
        }
    }
}

void ProblemsPanel::update_memory(const BuildMetrics& metrics) {
    const MemoryUse& memory = metrics.memory;
    if (!memory.known || memory.flash_used < 0) {
        if (auto* label = flash_label.get()) {
            label->set_text("FLASH  sin datos de memoria en el ultimo build");
            label->set_text_color(ui::palette::kMuted);
        }
    } else if (auto* label = flash_label.get()) {
        std::string text = "FLASH [" + usage_bar(memory.flash_used, memory.flash_max)
            + "] " + format_bytes(memory.flash_used) + "/"
            + format_bytes(memory.flash_max) + " "
            + percentage_text(metrics.flash_percent, memory.flash_used, memory.flash_max)
            + "  Δ " + format_delta(metrics.flash_delta, metrics.has_flash_delta);
        label->set_text(ui::truncate_text(text, 74));
        label->set_text_color(memory_color(memory.flash_used, memory.flash_max));
    }

    if (memory.ram_used < 0) {
        if (auto* label = ram_label.get()) {
            label->set_text("RAM    sin datos de memoria en el ultimo build");
            label->set_text_color(ui::palette::kMuted);
        }
    } else if (auto* label = ram_label.get()) {
        std::string text = "RAM   [" + usage_bar(memory.ram_used, memory.ram_max)
            + "] " + format_bytes(memory.ram_used) + "/"
            + format_bytes(memory.ram_max) + " "
            + percentage_text(metrics.ram_percent, memory.ram_used, memory.ram_max)
            + "  Δ " + format_delta(metrics.ram_delta, metrics.has_ram_delta);
        label->set_text(ui::truncate_text(text, 74));
        label->set_text_color(memory_color(memory.ram_used, memory.ram_max));
    }
}

void ProblemsPanel::apply_job_result(const JobInfo& job, const BuildMetrics& metrics) {
    const BuildReport report =
        parse_build_output(job.log, job.prepared_dir, job.source_path);
    diagnostics = report.diagnostics;
    rebuild_problem_items();
    update_memory(metrics);

    if (auto* label = status_label.get()) {
        const int errors = report.error_count();
        const int warnings = report.warning_count();
        std::string state_text;
        std::uint16_t color = ui::palette::kText;
        switch (job.state) {
            case JobState::Success:
                state_text = "OK";
                color = ui::palette::kAccentGreen;
                break;
            case JobState::Failed:
                state_text = "ERROR";
                color = ui::palette::kError;
                break;
            case JobState::Cancelled:
                state_text = "CANCELADO";
                color = ui::palette::kWarning;
                break;
            case JobState::Running:
                state_text = "EN CURSO";
                color = ui::palette::kWarning;
                break;
            case JobState::Idle:
                state_text = "listo";
                color = ui::palette::kMuted;
                break;
        }
        const std::string text = state_text + " · " + job.message + " · "
            + format_duration(metrics.duration_seconds) + " · "
            + std::to_string(errors) + " errores, " + std::to_string(warnings)
            + " avisos";
        label->set_text(ui::truncate_text(text, 74));
        label->set_text_color(color);
    }

    if (diagnostics.empty()) {
        if (auto* list = problems.get()) list->set_visible(false);
        if (auto* label = empty_label.get()) label->set_visible(true);
        if (job.state == JobState::Success) {
            set_empty_message("Sin problemas: el build no reporto errores ni avisos.",
                              ui::palette::kAccentGreen);
        } else {
            set_empty_message("Sin diagnosticos en el ultimo build.", ui::palette::kMuted);
        }
    } else {
        if (auto* label = empty_label.get()) label->set_visible(false);
        if (auto* list = problems.get()) list->set_visible(true);
    }
}

void ProblemsPanel::on_problem_activated(int index) {
    if (index < 0 || index >= static_cast<int>(diagnostics.size())) return;
    const Diagnostic item = diagnostics[static_cast<std::size_t>(index)];

    if (std::filesystem::exists(item.file)) {
        std::error_code code;
        if (std::filesystem::is_regular_file(item.file, code) && !code) {
            if (callbacks.is_within_root(item.file)) callbacks.select_in_tree(item.file);
            callbacks.open_in_editor(item.file, item.line);
            return;
        }
    }

    callbacks.log_line("[!] no encuentro " + item.file.string());
}

} // namespace gatu
