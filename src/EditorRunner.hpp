#ifndef GUAYABA_ARDUINO_TUI_EDITORRUNNER_HPP
#define GUAYABA_ARDUINO_TUI_EDITORRUNNER_HPP

#include <string>
#include <vector>

namespace gatu {

struct EditorRunResult {
    bool launched = false;
    bool exited = false;
    int exit_code = -1;
    std::string error;
};

/*
    Runs the editor in the foreground and waits for it. The terminal must have
    been handed back to the process by the caller (SceneManager::suspend_terminal).
    stdout/stderr/stdin are inherited, so the editor draws on the real screen.
*/
EditorRunResult run_in_terminal(const std::vector<std::string>& argv);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_EDITORRUNNER_HPP
