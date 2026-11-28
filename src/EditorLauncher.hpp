#ifndef GUAYABA_ARDUINO_TUI_EDITORLAUNCHER_HPP
#define GUAYABA_ARDUINO_TUI_EDITORLAUNCHER_HPP

#include <filesystem>
#include <string>
#include <vector>

namespace gatu {

namespace fs = std::filesystem;

struct EditorCommand {
    std::vector<std::string> argv;
    std::string error;
    bool ok() const { return !argv.empty() && error.empty(); }
};

// $VISUAL, then $EDITOR, then the first of nano/vi found in PATH. The configured
// value wins over the environment when it is not empty.
std::string resolve_editor(const std::string& configured);

/*
    Splits an editor command line ("code --wait", "vim -u NONE") into argv.
    Quotes and backslash escapes are honoured; no shell expansion happens.
*/
std::vector<std::string> split_command_line(const std::string& command, std::string* error);

/*
    Builds the argv to open `file` at `line` (0 or less means no line). Editors
    known to understand "+N" get it inserted before the path; for the rest the
    path is appended and the caller should mention the line in the log.
*/
EditorCommand build_editor_command(const std::string& configured,
                                   const fs::path& file, int line);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_EDITORLAUNCHER_HPP
