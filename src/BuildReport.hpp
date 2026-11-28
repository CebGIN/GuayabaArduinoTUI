#ifndef GUAYABA_ARDUINO_TUI_BUILDREPORT_HPP
#define GUAYABA_ARDUINO_TUI_BUILDREPORT_HPP

#include <filesystem>
#include <string>
#include <vector>

namespace gatu {

namespace fs = std::filesystem;

enum class DiagnosticSeverity {
    Error,
    Warning,
    Note,
};

struct Diagnostic {
    fs::path file;       // mapped back to the original source when possible
    int line = 0;
    int column = 0;
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    std::string message;
    bool mapped = false; // true when `file` was remapped from the build cache
};

struct MemoryUse {
    bool known = false;
    long flash_used = -1;
    long flash_max = -1;
    long ram_used = -1;
    long ram_max = -1;
};

struct BuildReport {
    std::vector<Diagnostic> diagnostics;
    MemoryUse memory;

    int error_count() const;
    int warning_count() const;
    bool empty() const { return diagnostics.empty() && !memory.known; }
};

// Removes ANSI CSI/OSC sequences, useful when arduino-cli ignored --no-color.
std::string strip_ansi(const std::string& text);

/*
    Parses the compiler output into diagnostics and memory usage.

    `prepared_dir` is the cache folder arduino-cli compiled and `source` the file
    the user selected. Paths inside the cache are mapped back to the originals:
    the main .ino to `source`, copied headers to their sibling in the source
    folder. Errors in libraries keep their absolute path.
*/
BuildReport parse_build_output(const std::string& log,
                               const fs::path& prepared_dir = {},
                               const fs::path& source = {});

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_BUILDREPORT_HPP
