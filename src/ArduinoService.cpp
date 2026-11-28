#include "ArduinoService.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <system_error>
#include <vector>

#include <unistd.h>

#include "Json.hpp"
#include "Process.hpp"
#include "SketchRepository.hpp"

namespace gatu {

namespace {

std::string first_line(const std::string& text) {
    const std::size_t end = text.find_first_of("\r\n");
    return end == std::string::npos ? text : text.substr(0, end);
}

std::vector<fs::path> serial_candidates() {
    std::vector<fs::path> candidates;
    std::error_code error;
    for (const fs::directory_entry& entry : fs::directory_iterator("/dev", error)) {
        if (error) break;
        const std::string name = entry.path().filename().string();
        if (name.rfind("ttyUSB", 0) == 0 || name.rfind("ttyACM", 0) == 0) {
            candidates.push_back(entry.path());
        }
    }
    std::sort(candidates.begin(), candidates.end());
    return candidates;
}

DetectedPort make_dev_port(const fs::path& path) {
    DetectedPort port;
    port.address = path.string();
    port.protocol = "serial";
    port.protocol_label = "Puerto serie (/dev)";
    port.can_read = access(port.address.c_str(), R_OK) == 0;
    port.can_write = access(port.address.c_str(), W_OK) == 0;
    return port;
}

// arduino-cli's serial-discovery hides ports the user cannot open, so a board
// connected without dialout permissions looks like "no ports" rather than a
// permission error. Fall back to /dev so the UI can say what is going on.
BoardInfo detect_port_in_dev(const std::string& wanted) {
    BoardInfo info;

    const std::vector<fs::path> candidates = serial_candidates();
    for (const fs::path& candidate : candidates) info.ports.push_back(make_dev_port(candidate));

    DetectedPort chosen;
    bool found = false;
    if (!wanted.empty() && wanted != "auto") {
        for (const DetectedPort& port : info.ports) {
            if (port.address == wanted) {
                chosen = port;
                found = true;
                break;
            }
        }
    } else if (!info.ports.empty()) {
        chosen = info.ports.front();
        found = true;
    }

    if (!found) return info;

    info.present = true;
    info.port = chosen.address;
    info.protocol = chosen.protocol;
    info.protocol_label = chosen.protocol_label;
    info.can_read = chosen.can_read;
    info.can_write = chosen.can_write;
    if (!info.can_write) {
        info.scan_error = "sin permiso sobre " + info.port
            + ": agrega tu usuario al grupo dialout y vuelve a entrar";
    }
    return info;
}

} // namespace

ArduinoService::ArduinoService(std::shared_ptr<SharedState> state, Config config)
    : state(std::move(state)), config(std::move(config)) {
    scanner_thread = std::thread(&ArduinoService::scanner_loop, this);
}

ArduinoService::~ArduinoService() {
    {
        std::lock_guard<std::mutex> lock(scan_mutex);
        scan_stop = true;
    }
    scan_cv.notify_all();
    scan_cancel.store(true);

    cancel_requested.store(true);

    if (scanner_thread.joinable()) scanner_thread.join();
    if (job_thread.joinable()) job_thread.join();
}

Config ArduinoService::config_copy() const {
    std::lock_guard<std::mutex> lock(config_mutex);
    return config;
}

Config ArduinoService::config_snapshot() const {
    return config_copy();
}

std::string ArduinoService::effective_port() const {
    const Config current = config_copy();
    if (current.port != "auto" && !current.port.empty()) return current.port;
    return state->board_snapshot().port;
}

void ArduinoService::set_port(std::string port) {
    {
        std::lock_guard<std::mutex> lock(config_mutex);
        config.port = port.empty() ? "auto" : std::move(port);
    }
    scan_cv.notify_all();
}

void ArduinoService::set_fqbn(std::string fqbn) {
    {
        std::lock_guard<std::mutex> lock(config_mutex);
        config.fqbn = std::move(fqbn);
    }
    scan_cv.notify_all();
}

void ArduinoService::rescan_now() {
    scan_cv.notify_all();
}

bool ArduinoService::start_compile(const fs::path& source) {
    JobRequest request;
    request.kind = JobRequest::Kind::Compile;
    request.source = source;
    return start_job(std::move(request));
}

bool ArduinoService::start_upload(const fs::path& source, const std::string& port) {
    JobRequest request;
    request.kind = JobRequest::Kind::Upload;
    request.source = source;
    request.port = port;
    return start_job(std::move(request));
}

void ArduinoService::cancel() {
    cancel_requested.store(true);
}

void ArduinoService::run_job(JobRequest request) {
    const bool upload = request.kind == JobRequest::Kind::Upload;
    const std::string action = upload ? "subir" : "compilar";

    state->start_job(action, request.source.filename().string());
    state->append_job_log("$ " + request.source.string() + "\n");

    if (upload && request.port.empty()) {
        state->finish_job(JobState::Failed, "No hay puerto: conecta el Arduino o pasa --port", 1);
        job_busy.store(false);
        return;
    }

    state->set_job_message("Preparando sketch...");
    const PreparedSketch prepared = prepare_sketch(request.source, default_cache_dir());
    if (!prepared.ok) {
        state->append_job_log(prepared.error + "\n");
        state->finish_job(JobState::Failed, first_line(prepared.error), 1);
        job_busy.store(false);
        return;
    }
    if (!prepared.log.empty()) state->append_job_log(prepared.log);
    state->set_job_inputs(prepared.directory, request.source);

    int compile_exit = 0;
    run_compile(prepared.directory, prepared.name, compile_exit);

    if (cancel_requested.load()) {
        state->finish_job(JobState::Cancelled, "Cancelado", 130);
        job_busy.store(false);
        return;
    }

    if (compile_exit != 0) {
        state->finish_job(JobState::Failed,
                          "Error de compilacion (exit " + std::to_string(compile_exit) + ")",
                          compile_exit);
        job_busy.store(false);
        return;
    }

    if (!upload) {
        state->finish_job(JobState::Success, "Compilacion correcta", 0);
        job_busy.store(false);
        return;
    }

    int upload_exit = 0;
    run_upload(prepared.directory, request.port, upload_exit);

    if (cancel_requested.load()) {
        state->finish_job(JobState::Cancelled, "Cancelado", 130);
    } else if (upload_exit != 0) {
        state->finish_job(JobState::Failed,
                          "Error de subida (exit " + std::to_string(upload_exit) + ")",
                          upload_exit);
    } else {
        state->finish_job(JobState::Success, "Subida correcta", 0);
    }

    job_busy.store(false);
}

bool ArduinoService::start_job(JobRequest request) {
    if (job_busy.exchange(true)) return false;

    // The previous worker already finished; reap it before reusing the slot.
    if (job_thread.joinable()) job_thread.join();

    cancel_requested.store(false);
    job_thread = std::thread(&ArduinoService::run_job, this, std::move(request));
    return true;
}

void ArduinoService::run_compile(const fs::path& sketch_directory, const std::string& name,
                                 int& exit_code) {
    state->set_job_message("Compilando " + name + "...");

    const Config current = config_copy();
    const std::vector<std::string> argv = {
        current.arduino_cli,
        "compile",
        "--no-color",
        "--fqbn", current.fqbn,
        "--warnings", "default",
        sketch_directory.string(),
    };

    state->append_job_log("$ " + quote_argv(argv) + "\n");

    const ProcessResult result = run_process(
        argv, 0, &cancel_requested,
        [this](const std::string& chunk) { state->append_job_log(chunk); });

    if (!result.spawned) {
        state->append_job_log(result.spawn_error + "\n");
        state->append_job_log("Revisa que '" + current.arduino_cli + "' exista en el PATH.\n");
        exit_code = 127;
        return;
    }

    exit_code = result.exit_code;
}

void ArduinoService::run_upload(const fs::path& sketch_directory, const std::string& port,
                                int& exit_code) {
    state->set_job_message("Subiendo a " + port + "...");

    const Config current = config_copy();
    const std::vector<std::string> argv = {
        current.arduino_cli,
        "upload",
        "--no-color",
        "-p", port,
        "--fqbn", current.fqbn,
        sketch_directory.string(),
    };

    state->append_job_log("$ " + quote_argv(argv) + "\n");

    const ProcessResult result = run_process(
        argv, 0, &cancel_requested,
        [this](const std::string& chunk) { state->append_job_log(chunk); });

    if (!result.spawned) {
        state->append_job_log(result.spawn_error + "\n");
        exit_code = 127;
        return;
    }

    exit_code = result.exit_code;
}

void ArduinoService::scanner_loop() {
    while (true) {
        refresh_board();

        std::unique_lock<std::mutex> lock(scan_mutex);
        scan_cv.wait_for(lock, std::chrono::seconds(2), [this] { return scan_stop; });
        if (scan_stop) break;
    }
}

void ArduinoService::refresh_board() {
    BoardInfo info;
    const Config current = config_copy();

    const std::vector<std::string> argv = {
        current.arduino_cli,
        "board", "list", "--format", "json",
    };

    const ProcessResult result = run_process(argv, 5000, &scan_cancel);

    if (!result.spawned) {
        info.scan_error = "arduino-cli no encontrado: " + result.spawn_error;
        state->set_board(info);
        return;
    }

    if (result.timed_out) {
        info.scan_error = "arduino-cli board list no respondio";
        state->set_board(info);
        return;
    }

    if (result.exit_code != 0) {
        info.scan_error = "arduino-cli board list fallo (exit "
            + std::to_string(result.exit_code) + ")";
        state->set_board(info);
        return;
    }

    JsonValue document;
    std::string parse_error;
    if (!JsonValue::parse(result.output, document, &parse_error)) {
        info.scan_error = "respuesta de arduino-cli no es JSON: " + parse_error;
        state->set_board(info);
        return;
    }

    const JsonValue* detected = document.find("detected_ports");
    if (detected == nullptr || !detected->is_array()) {
        info.scan_error = "arduino-cli board list no devolvio detected_ports";
        state->set_board(info);
        return;
    }

    std::vector<const JsonValue*> port_objects;
    for (const JsonValue& entry : detected->items()) {
        const JsonValue* port = entry.find("port");
        if (port == nullptr || !port->is_object()) continue;

        const std::string address = port->string_or("address");
        if (address.empty()) continue;

        DetectedPort candidate;
        candidate.address = address;
        candidate.protocol = port->string_or("protocol");
        candidate.protocol_label = port->string_or("protocol_label");
        candidate.can_read = access(address.c_str(), R_OK) == 0;
        candidate.can_write = access(address.c_str(), W_OK) == 0;

        if (const JsonValue* matching = port->find("matching_boards");
            matching != nullptr && matching->is_array() && !matching->items().empty()) {
            candidate.board_name = matching->items().front().string_or("name");
            candidate.fqbn = matching->items().front().string_or("fqbn");
        }

        info.ports.push_back(candidate);
        port_objects.push_back(port);
    }

    int chosen_index = -1;
    if (current.port != "auto" && !current.port.empty()) {
        for (int index = 0; index < static_cast<int>(info.ports.size()); ++index) {
            if (info.ports[static_cast<std::size_t>(index)].address == current.port) {
                chosen_index = index;
                break;
            }
        }
    } else {
        for (int index = 0; index < static_cast<int>(info.ports.size()); ++index) {
            if (info.ports[static_cast<std::size_t>(index)].protocol == "serial") {
                chosen_index = index;
                break;
            }
        }
        if (chosen_index < 0 && !info.ports.empty()) chosen_index = 0;
    }

    if (chosen_index < 0) {
        BoardInfo fallback = detect_port_in_dev(current.port);
        if (fallback.present) {
            state->set_board(fallback);
            return;
        }

        // No board-list port was usable, but /dev may still have candidates the
        // serial discovery hid. Keep them so the picker can show them.
        info.ports = std::move(fallback.ports);

        if (current.port != "auto" && !current.port.empty()) {
            info.scan_error = "no se detecto el puerto " + current.port;
        }
        state->set_board(info);
        return;
    }

    const JsonValue* chosen = port_objects[static_cast<std::size_t>(chosen_index)];
    const DetectedPort& picked = info.ports[static_cast<std::size_t>(chosen_index)];

    info.present = true;
    info.port = picked.address;
    info.protocol = picked.protocol;
    info.protocol_label = picked.protocol_label;
    info.matching_board = picked.board_name;
    info.matching_fqbn = picked.fqbn;

    if (const JsonValue* properties = chosen->find("properties")) {
        info.vid = properties->string_or("vid");
        info.pid = properties->string_or("pid");
        info.serial = properties->string_or("serialNumber");
    }

    info.can_read = picked.can_read;
    info.can_write = picked.can_write;

    state->set_board(info);
}

} // namespace gatu
