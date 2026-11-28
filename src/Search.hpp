#ifndef GUAYABA_ARDUINO_TUI_SEARCH_HPP
#define GUAYABA_ARDUINO_TUI_SEARCH_HPP

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace gatu {

namespace fs = std::filesystem;

struct SearchHit {
    fs::path file;
    int line = 0;
    int column = 0;
    std::string preview;
};

struct SearchOptions {
    std::size_t max_results = 200;
    std::size_t max_file_size = 512 * 1024;
    std::size_t max_preview = 120;
};

/*
    Case-insensitive substring search over text files under `root`. Skips hidden
    directories, build output, binary files and anything above max_file_size.
    Results are ordered by path and line.
*/
std::vector<SearchHit> search_text(const fs::path& root, const std::string& query,
                                   const SearchOptions& options = {});

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_SEARCH_HPP
