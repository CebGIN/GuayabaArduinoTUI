#include "BuildReport.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>

namespace gatu {

namespace {

bool is_within(const fs::path& child, const fs::path& parent) {
    if (parent.empty()) return false;

    fs::path normalized_child = child.lexically_normal();
    fs::path normalized_parent = parent.lexically_normal();
    if (normalized_child == normalized_parent) return true;

    auto child_it = normalized_child.begin();
    for (auto parent_it = normalized_parent.begin();
         parent_it != normalized_parent.end(); ++parent_it, ++child_it) {
        if (parent_it->empty()) continue;
        if (child_it == normalized_child.end() || *child_it != *parent_it) return false;
    }
    return true;
}

fs::path map_path(const fs::path& path, const fs::path& prepared_dir,
                  const fs::path& source) {
    if (prepared_dir.empty() || source.empty()) return path;
    if (!is_within(path, prepared_dir)) return path;

    // The sketch name is sanitized before arduino-cli sees it, so use the cache
    // folder's name rather than the original stem (which may contain spaces).
    if (path.filename() == prepared_dir.filename().string() + ".ino") return source;
    return source.parent_path() / path.filename();
}

std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool starts_with_ci(const std::string& text, const std::string& prefix) {
    if (text.size() < prefix.size()) return false;
    for (std::size_t index = 0; index < prefix.size(); ++index) {
        const unsigned char a = static_cast<unsigned char>(text[index]);
        const unsigned char b = static_cast<unsigned char>(prefix[index]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

bool parse_number(const std::string& text, long& out) {
    try {
        std::size_t consumed = 0;
        const long value = std::stol(text, &consumed);
        if (consumed == 0) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

MemoryUse parse_memory(const std::vector<std::string>& lines) {
    MemoryUse memory;

    const std::regex first_bytes(R"((\d+)\s+bytes)");
    const std::regex maximum(R"((?:ximo\s+es|maximum\s+is)\s+(\d+)\s+bytes)",
                             std::regex::icase);

    bool flash_seen = false;
    bool ram_seen = false;

    for (const std::string& line : lines) {
        const bool flash = starts_with_ci(trim(line), "sketch uses")
            || line.find("Sketch usa") != std::string::npos;
        const bool ram = starts_with_ci(trim(line), "global variables use")
            || line.find("variables Globales usan") != std::string::npos
            || line.find("variables globales usan") != std::string::npos;

        if (!flash && !ram) continue;

        std::smatch match;
        long used = -1;
        if (std::regex_search(line, match, first_bytes) && match.size() > 1) {
            parse_number(match[1].str(), used);
        }

        long maximum_value = -1;
        if (std::regex_search(line, match, maximum) && match.size() > 1) {
            parse_number(match[1].str(), maximum_value);
        }

        if (flash) {
            memory.flash_used = used;
            memory.flash_max = maximum_value;
            flash_seen = used >= 0;
        } else if (ram) {
            memory.ram_used = used;
            memory.ram_max = maximum_value;
            ram_seen = used >= 0;
        }
    }

    memory.known = flash_seen || ram_seen;
    return memory;
}

} // namespace

std::string strip_ansi(const std::string& text) {
    std::string out;
    out.reserve(text.size());

    for (std::size_t index = 0; index < text.size(); ++index) {
        const char c = text[index];
        if (c != '\x1b') {
            out.push_back(c);
            continue;
        }

        if (index + 1 >= text.size()) break;
        const char next = text[index + 1];

        if (next == '[') {
            index += 2;
            while (index < text.size() && !(text[index] >= '@' && text[index] <= '~')) {
                ++index;
            }
        } else if (next == ']') {
            index += 2;
            while (index < text.size() && text[index] != '\x07'
                   && !(text[index] == '\x1b' && index + 1 < text.size()
                        && text[index + 1] == '\\')) {
                ++index;
            }
            if (index < text.size() && text[index] == '\x1b') ++index;
        } else {
            ++index;
        }
    }

    return out;
}

int BuildReport::error_count() const {
    return static_cast<int>(std::count_if(
        diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& item) { return item.severity == DiagnosticSeverity::Error; }));
}

int BuildReport::warning_count() const {
    return static_cast<int>(std::count_if(
        diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& item) { return item.severity == DiagnosticSeverity::Warning; }));
}

BuildReport parse_build_output(const std::string& log, const fs::path& prepared_dir,
                               const fs::path& source) {
    BuildReport report;

    const std::string clean = strip_ansi(log);
    std::vector<std::string> lines;
    std::istringstream stream(clean);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }

    // The file part is non-greedy: with a greedy `.+`, "file.ino:2:11: error"
    // would parse as file "file.ino:2", line 11 and no column.
    const std::regex diagnostic(
        R"(^(.+?):(\d+):(?:(\d+):)?\s*(fatal error|error|warning|note):\s*(.*)$)",
        std::regex::icase);

    for (const std::string& current : lines) {
        std::smatch match;
        if (!std::regex_match(current, match, diagnostic)) continue;
        if (match.size() < 6) continue;

        Diagnostic item;
        item.file = fs::path(match[1].str());

        long number = 0;
        if (parse_number(match[2].str(), number)) item.line = static_cast<int>(number);

        if (match[3].matched && !match[3].str().empty()) {
            long column = 0;
            if (parse_number(match[3].str(), column)) item.column = static_cast<int>(column);
        }

        const std::string severity = match[4].str();
        if (starts_with_ci(severity, "warning")) {
            item.severity = DiagnosticSeverity::Warning;
        } else if (starts_with_ci(severity, "note")) {
            item.severity = DiagnosticSeverity::Note;
        } else {
            item.severity = DiagnosticSeverity::Error;
        }

        item.message = trim(match[5].str());
        item.mapped = false;

        const fs::path original = map_path(item.file, prepared_dir, source);
        if (original != item.file) {
            item.file = original;
            item.mapped = true;
        }

        const bool duplicate = std::any_of(
            report.diagnostics.begin(), report.diagnostics.end(),
            [&](const Diagnostic& other) {
                return other.file == item.file && other.line == item.line
                    && other.column == item.column && other.severity == item.severity
                    && other.message == item.message;
            });
        if (duplicate) continue;

        report.diagnostics.push_back(std::move(item));
        if (report.diagnostics.size() >= 200) break;
    }

    report.memory = parse_memory(lines);
    return report;
}

} // namespace gatu
