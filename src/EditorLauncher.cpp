#include "EditorLauncher.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include <unistd.h>

namespace gatu {

namespace {

std::string lower_copy(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool is_executable_in_path(const std::string& name) {
    const char* path = std::getenv("PATH");
    if (path == nullptr) return false;

    std::string current;
    for (const char* cursor = path;; ++cursor) {
        if (*cursor == ':' || *cursor == '\0') {
            const std::string directory = current.empty() ? "." : current;
            const std::string candidate = directory + "/" + name;
            if (access(candidate.c_str(), X_OK) == 0) return true;
            current.clear();
            if (*cursor == '\0') break;
        } else {
            current.push_back(*cursor);
        }
    }
    return false;
}

bool editor_understands_line(const std::string& executable) {
    std::string base = executable;
    const std::size_t slash = base.find_last_of('/');
    if (slash != std::string::npos) base = base.substr(slash + 1);
    base = lower_copy(base);

    return base == "vi" || base == "vim" || base == "nvim" || base == "nano"
        || base == "emacs" || base == "pico";
}

} // namespace

std::string resolve_editor(const std::string& configured) {
    if (!configured.empty()) return configured;

    const char* visual = std::getenv("VISUAL");
    if (visual != nullptr && visual[0] != '\0') return visual;

    const char* editor = std::getenv("EDITOR");
    if (editor != nullptr && editor[0] != '\0') return editor;

    if (is_executable_in_path("nano")) return "nano";
    if (is_executable_in_path("vi")) return "vi";
    return "nano";
}

std::vector<std::string> split_command_line(const std::string& command, std::string* error) {
    std::vector<std::string> tokens;
    std::string current;
    bool in_token = false;
    char quote = '\0';

    auto fail = [&](const std::string& message) {
        if (error != nullptr) *error = message;
        return std::vector<std::string>{};
    };

    for (std::size_t index = 0; index < command.size(); ++index) {
        const char c = command[index];

        if (quote != '\0') {
            if (c == quote) {
                quote = '\0';
            } else if (c == '\\' && quote == '"' && index + 1 < command.size()) {
                current.push_back(command[++index]);
            } else {
                current.push_back(c);
            }
            in_token = true;
            continue;
        }

        if (c == '\'' || c == '"') {
            quote = c;
            in_token = true;
        } else if (c == '\\' && index + 1 < command.size()) {
            current.push_back(command[++index]);
            in_token = true;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (in_token) {
                tokens.push_back(current);
                current.clear();
                in_token = false;
            }
        } else {
            current.push_back(c);
            in_token = true;
        }
    }

    if (quote != '\0') return fail("comillas sin cerrar en el editor: " + command);
    if (in_token) tokens.push_back(current);
    if (tokens.empty()) return fail("el editor esta vacio");

    return tokens;
}

EditorCommand build_editor_command(const std::string& configured,
                                   const fs::path& file, int line) {
    EditorCommand result;

    std::string split_error;
    result.argv = split_command_line(resolve_editor(configured), &split_error);
    if (result.argv.empty()) {
        result.error = split_error;
        return result;
    }

    if (line > 0 && editor_understands_line(result.argv.front())) {
        result.argv.push_back("+" + std::to_string(line));
    }
    result.argv.push_back(file.string());
    return result;
}

} // namespace gatu
