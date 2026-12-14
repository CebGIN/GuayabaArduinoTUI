#ifndef GUAYABA_ARDUINO_TUI_BUILDMETRICS_HPP
#define GUAYABA_ARDUINO_TUI_BUILDMETRICS_HPP

#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "BuildReport.hpp"

namespace gatu {

/*
    Metrics of a single compilation.

    `memory` reuses the MemoryUse produced by BuildReport (used/max bytes and
    `known`). Percentages are calculated from used/max when max > 0 and stay
    -1.0 otherwise, so an unknown maximum never divides by zero.

    Deltas compare this build with the previous one recorded for the same sketch
    key. `has_previous` is false for the first build of a key. A delta is only
    valid when both builds have that metric (`has_flash_delta` /
    `has_ram_delta`) and may be negative.
*/
struct BuildMetrics {
    MemoryUse memory;
    double duration_seconds = 0.0;
    double flash_percent = -1.0;
    double ram_percent = -1.0;

    bool has_previous = false;
    long flash_delta = 0;
    long ram_delta = 0;
    bool has_flash_delta = false;
    bool has_ram_delta = false;
};

/*
    Parses the compiler log into build metrics. `duration_seconds` is supplied
    by the caller (usually measured around the compile job) and stored as-is.

    Standard AVR/ESP32 summaries are parsed through parse_build_output(); this
    function adds percentages, infers the RAM maximum from "leaving N bytes"
    when the explicit maximum is absent and accepts alternate Flash:/RAM:
    summary lines using "used X bytes from Y bytes".
*/
BuildMetrics parse_build_metrics(const std::string& log,
                                 double duration_seconds = 0.0);

/*
    In-memory store of the latest build metrics per sketch key.

    record() parses the log, attaches the delta against the previous entry for
    the same key and replaces the stored entry. A failed build without memory
    lines is stored too, but deltas only use metrics that are known in both
    builds. Nothing is persisted to disk.
*/
class BuildMetricsTracker {
public:
    BuildMetrics record(const std::string& sketch_key,
                        const std::string& log,
                        double duration_seconds);

    std::optional<BuildMetrics> last(const std::string& sketch_key) const;
    bool has(const std::string& sketch_key) const;

    void reset(const std::string& sketch_key);
    void reset();

private:
    mutable std::mutex mutex;
    std::map<std::string, BuildMetrics> history;
};

// Helpers for rendering metrics; unknown values use "?" / "sin referencia".
std::string format_bytes(long bytes);
std::string format_delta(long delta, bool available);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_BUILDMETRICS_HPP
