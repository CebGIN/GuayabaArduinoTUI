#ifndef GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <guayaba/Guayaba.hpp>

#include "BuildReport.hpp"

namespace gatu {

struct JobInfo;

/*
    Panel de problemas y uso de memoria: lista de diagnosticos, titulo
    ACTIVIDAD/PROBLEMAS, barras FLASH/RAM y apertura de errores en el editor.
*/
class ProblemsPanel {
public:
    struct Callbacks {
        std::function<void(const std::string&)> log_line;
        std::function<std::string(const std::filesystem::path&)> relative_display;
        std::function<bool(const std::filesystem::path&)> is_within_root;
        std::function<void(const std::filesystem::path&)> select_in_tree;
        std::function<void(const std::filesystem::path&, int)> open_in_editor;
        std::function<void()> focus_tree;
    };

    explicit ProblemsPanel(Callbacks callbacks);

    static void build_memory_widgets(guayaba::NodeRef<guayaba::VBox>& right_column);
    static void build_problem_list(guayaba::NodeRef<guayaba::VBox>& right_column);
    void bind(guayaba::Node& root);

    void reset_for_job();
    void apply_build_report(const JobInfo& job);
    void set_problems_visible(bool visible);
    void toggle_problems();
    void on_problem_activated(int index);

    bool list_is_focused() const;
    bool focus_if_visible();
    guayaba::NodeRef<guayaba::ListView> list_ref() const { return problems; }

private:
    void update_activity_title();
    void rebuild_problem_items();
    void update_memory_labels(const MemoryUse& memory);

    Callbacks callbacks;

    guayaba::NodeRef<guayaba::Label> flash_label;
    guayaba::NodeRef<guayaba::Label> ram_label;
    guayaba::NodeRef<guayaba::Label> activity_title;
    guayaba::NodeRef<guayaba::ScrollView> activity_scroll;
    guayaba::NodeRef<guayaba::ListView> problems;

    std::vector<Diagnostic> diagnostics;
    bool problems_visible = false;
    BuildReport last_report;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_PROBLEMSPANEL_HPP
