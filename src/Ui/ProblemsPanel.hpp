#ifndef GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "BuildMetrics.hpp"
#include "BuildReport.hpp"

namespace gatu {

struct JobInfo;

/*
    Pestana "4 Problemas": diagnosticos del ultimo build, memoria FLASH/RAM con
    delta contra el build anterior, duracion y estado del job.
*/
class ProblemsPanel {
public:
    struct Callbacks {
        std::function<void(const std::string&)> log_line;
        std::function<std::string(const std::filesystem::path&)> relative_display;
        std::function<bool(const std::filesystem::path&)> is_within_root;
        std::function<void(const std::filesystem::path&)> select_in_tree;
        std::function<void(const std::filesystem::path&, int)> open_in_editor;
    };

    explicit ProblemsPanel(Callbacks callbacks);

    void build(guayaba::NodeRef<guayaba::PanelContainer>& page);
    void apply_roles();

    void reset_for_job();
    void apply_job_result(const JobInfo& job, const BuildMetrics& metrics);
    void on_problem_activated(int index);

    bool list_is_focused() const;
    bool focus_if_visible();
    guayaba::NodeRef<guayaba::ListView> list_ref() const { return problems; }

private:
    void rebuild_problem_items();
    void update_memory(const BuildMetrics& metrics);
    void set_empty_message(const std::string& text, std::uint16_t color);

    Callbacks callbacks;

    guayaba::NodeRef<guayaba::Label> status_label;
    guayaba::NodeRef<guayaba::Label> flash_label;
    guayaba::NodeRef<guayaba::Label> ram_label;
    guayaba::NodeRef<guayaba::ListView> problems;
    guayaba::NodeRef<guayaba::Label> empty_label;

    std::vector<Diagnostic> diagnostics;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP
