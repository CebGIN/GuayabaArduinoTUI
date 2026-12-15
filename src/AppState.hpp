#ifndef GUAYABA_ARDUINO_TUI_APPSTATE_HPP
#define GUAYABA_ARDUINO_TUI_APPSTATE_HPP

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace gatu {

struct DetectedPort {
    std::string address;
    std::string label;  // etiqueta de arduino-cli (o la direccion si falta)
    std::string protocol;
    std::string protocol_label;
    std::string vid;
    std::string pid;
    std::string serial;
    std::string by_path; // enlace estable en /dev/serial/by-path
    std::string board_name;
    std::string fqbn;
    bool can_read = false;
    bool can_write = false;
};

struct BoardInfo {
    bool present = false;
    std::string port;
    std::string vid;
    std::string pid;
    std::string serial;
    std::string by_path;
    std::string protocol;
    std::string protocol_label;
    std::string matching_board;
    std::string matching_fqbn;
    bool can_read = false;
    bool can_write = false;
    std::string scan_error;

    // Every candidate arduino-cli reported (or every /dev/ttyUSB* found when it
    // reported none), for the port picker.
    std::vector<DetectedPort> ports;
};

enum class JobState {
    Idle,
    Running,
    Success,
    Failed,
    Cancelled,
};

struct JobInfo {
    JobState state = JobState::Idle;
    std::string action;   // "compilar" / "subir"
    std::string target;   // sketch file
    std::string message;
    int exit_code = 0;
    std::string log;
    std::uint64_t generation = 0;

    // Filled once the sketch is prepared: where arduino-cli compiles and which
    // original file it came from. The UI maps diagnostics back with these.
    std::filesystem::path prepared_dir;
    std::filesystem::path source_path;
};

/*
    The only state shared between the worker threads and the UI. Every read and
    write takes the mutex; the UI copies a snapshot once per refresh, so the
    frame never blocks on a long compile.
*/
class SharedState {
public:
    BoardInfo board_snapshot() const {
        std::lock_guard<std::mutex> lock(mutex);
        return board;
    }

    JobInfo job_snapshot() const {
        std::lock_guard<std::mutex> lock(mutex);
        return job;
    }

    void set_board(const BoardInfo& info) {
        std::lock_guard<std::mutex> lock(mutex);
        board = info;
    }

    void start_job(const std::string& action, const std::string& target) {
        std::lock_guard<std::mutex> lock(mutex);
        const std::uint64_t previous_generation = job.generation;
        job = JobInfo{};
        // La generacion es monotona entre trabajos: si se reiniciara a 0, un
        // trabajo rapido podria terminar con el mismo numero que el anterior y
        // la UI no detectaria el cambio.
        job.generation = previous_generation;
        job.state = JobState::Running;
        job.action = action;
        job.target = target;
        job.message = action + "...";
        ++job.generation;
    }

    void set_job_message(const std::string& message) {
        std::lock_guard<std::mutex> lock(mutex);
        job.message = message;
        ++job.generation;
    }

    void set_job_inputs(const std::filesystem::path& prepared,
                        const std::filesystem::path& source) {
        std::lock_guard<std::mutex> lock(mutex);
        job.prepared_dir = prepared;
        job.source_path = source;
        ++job.generation;
    }

    void append_job_log(const std::string& chunk) {
        std::lock_guard<std::mutex> lock(mutex);
        job.log += chunk;
        // Keep the tail: a runaway command should not grow the UI forever.
        constexpr std::size_t MAX_LOG = 256 * 1024;
        if (job.log.size() > MAX_LOG) {
            job.log.erase(0, job.log.size() - MAX_LOG);
            job.log.insert(0, "[...]\n");
        }
    }

    void finish_job(JobState state, const std::string& message, int exit_code) {
        std::lock_guard<std::mutex> lock(mutex);
        job.state = state;
        job.message = message;
        job.exit_code = exit_code;
        ++job.generation;
    }

    std::atomic<bool> shutting_down{false};

private:
    mutable std::mutex mutex;
    BoardInfo board;
    JobInfo job;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_APPSTATE_HPP
