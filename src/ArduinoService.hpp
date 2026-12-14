#ifndef GUAYABA_ARDUINO_TUI_ARDUINOSERVICE_HPP
#define GUAYABA_ARDUINO_TUI_ARDUINOSERVICE_HPP

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "AppState.hpp"
#include "Config.hpp"

namespace gatu {

namespace fs = std::filesystem;

/*
    Parsea la salida de `arduino-cli board list --format json` y devuelve un
    DetectedPort por cada puerto valido (con vid/pid/serial/label y la placa
    coincidente si existe). No consulta permisos ni ejecuta procesos.
*/
bool parse_board_list(const std::string& json,
                      std::vector<DetectedPort>& ports,
                      std::string* error = nullptr);

/*
    Owns the arduino-cli integration.

    Two threads:
      - the job worker compiles and uploads, one job at a time, streaming the
        tool output into SharedState;
      - the port scanner refreshes the detected board every couple of seconds.

    The UI never calls arduino-cli itself and never waits on it: it reads
    snapshots of SharedState and sends start_compile()/start_upload() requests.
*/
class ArduinoService {
public:
    ArduinoService(std::shared_ptr<SharedState> state, Config config);
    ~ArduinoService();

    ArduinoService(const ArduinoService&) = delete;
    ArduinoService& operator=(const ArduinoService&) = delete;

    // False when another job is already running.
    bool start_compile(const fs::path& source);
    bool start_upload(const fs::path& source, const std::string& port);

    void cancel();
    bool busy() const { return job_busy.load(); }

    // "auto" uses the detected port.
    std::string effective_port() const;

    // Runtime changes from the settings screen. They wake the scanner so the
    // board panel reflects the new port immediately.
    void set_port(std::string port);
    void set_fqbn(std::string fqbn);
    void rescan_now();

    Config config_snapshot() const;

private:
    struct JobRequest {
        enum class Kind { Compile, Upload };
        Kind kind = Kind::Compile;
        fs::path source;
        std::string port;
    };

    void run_job(JobRequest request);
    bool start_job(JobRequest request);
    void run_compile(const fs::path& sketch_directory, const std::string& name, int& exit_code);
    void run_upload(const fs::path& sketch_directory, const std::string& port, int& exit_code);

    void scanner_loop();
    void refresh_board();
    Config config_copy() const;

    std::shared_ptr<SharedState> state;
    mutable std::mutex config_mutex;
    Config config;

    std::atomic<bool> job_busy{false};
    std::atomic<bool> cancel_requested{false};
    std::atomic<bool> scan_cancel{false};
    std::thread job_thread;

    std::thread scanner_thread;
    mutable std::mutex scan_mutex;
    std::condition_variable scan_cv;
    bool scan_stop = false;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_ARDUINOSERVICE_HPP
