#include "Search.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <system_error>

namespace gatu {

namespace {

std::string lower_ascii(const std::string& text) {
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

bool is_text_extension(const fs::path& path) {
    std::string extension = path.extension().string();
    extension = lower_ascii(extension);
    return extension == ".ino" || extension == ".cpp" || extension == ".c"
        || extension == ".h" || extension == ".hpp" || extension == ".md"
        || extension == ".txt" || extension == ".ini" || extension == ".json"
        || extension == ".csv";
}

bool skip_directory(const std::string& name) {
    if (name.empty()) return false;
    if (name[0] == '.') return true;
    return name == "build" || name == "node_modules" || name == "third_party"
        || name == "cmake-build-debug" || name == "cmake-build-release";
}

std::string clean_preview(const std::string& line, std::size_t maximum) {
    std::string out;
    out.reserve(std::min(line.size(), maximum));
    bool previous_space = false;
    for (char c : line) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 0x20 || uc == 0x7F) {
            if (!previous_space && out.size() < maximum) {
                out.push_back(' ');
                previous_space = true;
            }
            continue;
        }
        if (c == ' ' || c == '\t') {
            if (!previous_space && out.size() < maximum) {
                out.push_back(' ');
                previous_space = true;
            }
            continue;
        }
        if (out.size() >= maximum) break;
        out.push_back(c);
        previous_space = false;
    }

    const std::size_t first = out.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    const std::size_t last = out.find_last_not_of(' ');
    return out.substr(first, last - first + 1);
}

} // namespace

std::vector<SearchHit> search_text(const fs::path& root, const std::string& query,
                                   const SearchOptions& options) {
    std::vector<SearchHit> hits;
    if (query.empty() || options.max_results == 0) return hits;

    const std::string needle = lower_ascii(query);
    std::error_code code;

    fs::recursive_directory_iterator iterator(
        root, fs::directory_options::skip_permission_denied, code);
    if (code) return hits;

    const fs::recursive_directory_iterator end;
    for (; iterator != end; iterator.increment(code)) {
        if (code) {
            code.clear();
            continue;
        }

        const fs::directory_entry& entry = *iterator;
        if (entry.is_directory(code) && !code) {
            if (skip_directory(entry.path().filename().string())) {
                iterator.disable_recursion_pending();
            }
            continue;
        }

        if (!entry.is_regular_file(code) || code) {
            code.clear();
            continue;
        }
        if (!is_text_extension(entry.path())) continue;

        const std::uintmax_t size = entry.file_size(code);
        if (code || size > options.max_file_size) {
            code.clear();
            continue;
        }

        std::ifstream file(entry.path(), std::ios::binary);
        if (!file.is_open()) continue;

        std::string line;
        int line_number = 0;
        while (std::getline(file, line)) {
            ++line_number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.find('\0') != std::string::npos) break; // binary in disguise

            const std::string haystack = lower_ascii(line);
            const std::size_t position = haystack.find(needle);
            if (position == std::string::npos) continue;

            SearchHit hit;
            hit.file = entry.path();
            hit.line = line_number;
            hit.column = static_cast<int>(position) + 1;
            hit.preview = clean_preview(line, options.max_preview);
            hits.push_back(std::move(hit));

            if (hits.size() >= options.max_results) return hits;
        }
    }

    std::sort(hits.begin(), hits.end(), [](const SearchHit& left, const SearchHit& right) {
        if (left.file != right.file) return left.file.string() < right.file.string();
        if (left.line != right.line) return left.line < right.line;
        return left.column < right.column;
    });
    return hits;
}

} // namespace gatu
