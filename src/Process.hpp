#ifndef GUAYABA_ARDUINO_TUI_PROCESS_HPP
#define GUAYABA_ARDUINO_TUI_PROCESS_HPP

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace gatu {

struct ProcessResult {
    bool spawned = false;
    bool timed_out = false;
    bool cancelled = false;
    int exit_code = -1;
    std::string output;      // stdout and stderr, interleaved
    std::string spawn_error; // why exec failed, if it did
};

/*
    Runs `argv` without a shell: no quoting and no injection surface.

    The child gets its own session (setsid), so cancelling kills the whole group,
    including whatever avrdude arduino-cli spawned. `on_output` is called from the
    calling thread with each chunk as it arrives (the caller is expected to be a
    worker thread).

    timeout_ms <= 0 means no timeout. `cancel` is polled every 100 ms.
*/
ProcessResult run_process(const std::vector<std::string>& argv,
                          int timeout_ms = 0,
                          std::atomic<bool>* cancel = nullptr,
                          const std::function<void(const std::string&)>& on_output = {},
                          std::size_t max_output = 512 * 1024);

std::string quote_argv(const std::vector<std::string>& argv);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_PROCESS_HPP
