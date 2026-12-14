#include "BuildMetrics.hpp"

#include <cctype>
#include <regex>
#include <sstream>

namespace gatu {
namespace {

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

bool contains_ci(const std::string& text, const std::string& needle) {
    if (needle.size() > text.size()) return false;
    for (std::size_t start = 0; start + needle.size() <= text.size(); ++start) {
        bool match = true;
        for (std::size_t offset = 0; offset < needle.size(); ++offset) {
            const unsigned char a = static_cast<unsigned char>(text[start + offset]);
            const unsigned char b = static_cast<unsigned char>(needle[offset]);
            if (std::tolower(a) != std::tolower(b)) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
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

/*
    Fills what the base BuildReport parser cannot know: the RAM maximum when the
    line only mentions the remaining bytes, and alternate summary formats such
    as "Flash: ... (used 123 bytes from 456 bytes)".
*/
void complete_memory(const std::string& log, MemoryUse& memory) {
    const std::regex first_bytes(R"((\d+)\s+bytes)");
    const std::regex leaving_bytes(R"((?:leaving|dejando)\s+(\d+)\s+bytes)",
                                   std::regex::icase);
    const std::regex maximum(R"((?:ximo\s+es|maximum\s+is)\s+(\d+)\s+bytes)",
                             std::regex::icase);
    const std::regex used_from(
        R"((?:usad[oa]s?|used)\s+(\d+)\s+bytes\s+(?:from|de|of)\s+(\d+)\s+bytes)",
        std::regex::icase);

    const std::string clean = strip_ansi(log);
    std::istringstream stream(clean);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string text = trim(line);
        if (text.empty()) continue;

        const bool standard_flash = starts_with_ci(text, "sketch uses")
            || contains_ci(text, "sketch usa");
        const bool standard_ram = starts_with_ci(text, "global variables use")
            || contains_ci(text, "variables globales usan");
        const bool alternate_flash = starts_with_ci(text, "flash:");
        const bool alternate_ram = starts_with_ci(text, "ram:");

        if (standard_flash || alternate_flash) {
            std::smatch match;
            long used = -1;
            long maximum_value = -1;
            if (std::regex_search(text, match, used_from) && match.size() > 2) {
                parse_number(match[1].str(), used);
                parse_number(match[2].str(), maximum_value);
            } else {
                if (std::regex_search(text, match, first_bytes) && match.size() > 1) {
                    parse_number(match[1].str(), used);
                }
                if (std::regex_search(text, match, maximum) && match.size() > 1) {
                    parse_number(match[1].str(), maximum_value);
                }
            }

            if (used >= 0) {
                if (memory.flash_used < 0) memory.flash_used = used;
                if (memory.flash_max < 0 && maximum_value >= 0) {
                    memory.flash_max = maximum_value;
                }
                memory.known = true;
            }
        } else if (standard_ram || alternate_ram) {
            std::smatch match;
            long used = -1;
            long maximum_value = -1;
            if (std::regex_search(text, match, used_from) && match.size() > 2) {
                parse_number(match[1].str(), used);
                parse_number(match[2].str(), maximum_value);
            } else {
                if (std::regex_search(text, match, first_bytes) && match.size() > 1) {
                    parse_number(match[1].str(), used);
                }
                if (std::regex_search(text, match, maximum) && match.size() > 1) {
                    parse_number(match[1].str(), maximum_value);
                }
            }

            if (used < 0) used = memory.ram_used;
            if (used >= 0) {
                if (memory.ram_used < 0) memory.ram_used = used;
                if (memory.ram_max < 0 && maximum_value >= 0) {
                    memory.ram_max = maximum_value;
                }
                if (memory.ram_max < 0) {
                    long leaving = -1;
                    if (std::regex_search(text, match, leaving_bytes)
                        && match.size() > 1) {
                        parse_number(match[1].str(), leaving);
                    }
                    // Global variables + space left for locals = dynamic memory.
                    if (leaving >= 0) memory.ram_max = used + leaving;
                }
                memory.known = true;
            }
        }
    }
}

double percent_of(long used, long maximum) {
    if (used < 0 || maximum <= 0) return -1.0;
    return 100.0 * static_cast<double>(used) / static_cast<double>(maximum);
}

} // namespace

BuildMetrics parse_build_metrics(const std::string& log,
                                 double duration_seconds) {
    BuildMetrics metrics;
    metrics.memory = parse_build_output(log).memory;
    complete_memory(log, metrics.memory);
    metrics.duration_seconds = duration_seconds;
    metrics.flash_percent = percent_of(metrics.memory.flash_used,
                                       metrics.memory.flash_max);
    metrics.ram_percent = percent_of(metrics.memory.ram_used,
                                     metrics.memory.ram_max);
    return metrics;
}

BuildMetrics BuildMetricsTracker::record(const std::string& sketch_key,
                                         const std::string& log,
                                         double duration_seconds) {
    BuildMetrics current = parse_build_metrics(log, duration_seconds);

    std::lock_guard<std::mutex> lock(mutex);
    const auto it = history.find(sketch_key);
    if (it != history.end()) {
        current.has_previous = true;
        const MemoryUse& previous = it->second.memory;
        if (current.memory.flash_used >= 0 && previous.flash_used >= 0) {
            current.flash_delta = current.memory.flash_used - previous.flash_used;
            current.has_flash_delta = true;
        }
        if (current.memory.ram_used >= 0 && previous.ram_used >= 0) {
            current.ram_delta = current.memory.ram_used - previous.ram_used;
            current.has_ram_delta = true;
        }
    }

    history[sketch_key] = current;
    return current;
}

std::optional<BuildMetrics> BuildMetricsTracker::last(
    const std::string& sketch_key) const {
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = history.find(sketch_key);
    if (it == history.end()) return std::nullopt;
    return it->second;
}

bool BuildMetricsTracker::has(const std::string& sketch_key) const {
    std::lock_guard<std::mutex> lock(mutex);
    return history.find(sketch_key) != history.end();
}

void BuildMetricsTracker::reset(const std::string& sketch_key) {
    std::lock_guard<std::mutex> lock(mutex);
    history.erase(sketch_key);
}

void BuildMetricsTracker::reset() {
    std::lock_guard<std::mutex> lock(mutex);
    history.clear();
}

std::string format_bytes(long bytes) {
    if (bytes < 0) return "?";
    return std::to_string(bytes) + " B";
}

std::string format_delta(long delta, bool available) {
    if (!available) return "sin referencia";
    std::string out;
    if (delta > 0) out = "+";
    else if (delta < 0) out = "-";
    const unsigned long magnitude = delta < 0
        ? static_cast<unsigned long>(-(delta + 1)) + 1UL
        : static_cast<unsigned long>(delta);
    out += std::to_string(magnitude);
    out += " B";
    return out;
}

} // namespace gatu
