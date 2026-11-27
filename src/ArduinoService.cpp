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

// arduino-cli's serial-discovery hides ports the user cannot open, so a board
// connected without dialout permissions looks like "no ports" rather than a
// permission error. Fall back to /dev so the UI can say what is going on.
BoardInfo detect_port_in_dev(const std::string& wanted) {
    BoardInfo info;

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

    fs::path chosen;
    if (!wanted.empty() && wanted != "auto") {
        for (const fs::path& candidate : candidates) {
            if (candidate.string() == wanted) {
                chosen = candidate;
                break;
            }
        }
    } else if (!candidates.empty()) {
        chosen = candidates.front();
    }

    if (chosen.empty()) return info;

    info.present = true;
    info.port = chosen.string();
    info.protocol = "serial";
    info.protocol_label = "Puerto serie (/dev)";
    info.can_read = access(info.port.c_str(), R_OK) == 0;
    info.can_write = access(info.port.c_str(), W_OK) == 0;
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

std::string ArduinoService::effective_port() const {
    if (config.port != "auto" && !config.port.empty()) return config.port;
    return state->board_snapshot().port;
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

    const std::vector<std::string> argv = {
        config.arduino_cli,
        "compile",
        "--fqbn", config.fqbn,
        "--warnings", "default",
        sketch_directory.string(),
    };

    state->append_job_log("$ " + quote_argv(argv) + "\n");

    const ProcessResult result = run_process(
        argv, 0, &cancel_requested,
        [this](const std::string& chunk) { state->append_job_log(chunk); });

    if (!result.spawned) {
        state->append_job_log(result.spawn_error + "\n");
        state->append_job_log("Revisa que '" + config.arduino_cli + "' exista en el PATH.\n");
        exit_code = 127;
        return;
    }

    exit_code = result.exit_code;
}

void ArduinoService::run_upload(const fs::path& sketch_directory, const std::string& port,
                                int& exit_code) {
    state->set_job_message("Subiendo a " + port + "...");

    const std::vector<std::string> argv = {
        config.arduino_cli,
        "upload",
        "-p", port,
        "--fqbn", config.fqbn,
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

    const std::vector<std::string> argv = {
        config.arduino_cli,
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

    const JsonValue* chosen = nullptr;
    for (const JsonValue& entry : detected->items()) {
        const JsonValue* port = entry.find("port");
        if (port == nullptr || !port->is_object()) continue;

        const std::string address = port->string_or("address");
        if (address.empty()) continue;

        if (config.port != "auto" && !config.port.empty()) {
            if (address == config.port) {
                chosen = port;
                break;
            }
            continue;
        }

        const std::string protocol = port->string_or("protocol");
        if (protocol == "serial") {
            chosen = port;
            break;
        }
        if (chosen == nullptr) chosen = port;
    }

    if (chosen == nullptr) {
        BoardInfo fallback = detect_port_in_dev(config.port);
        if (fallback.present) {
            state->set_board(fallback);
            return;
        }

        if (config.port != "auto" && !config.port.empty()) {
            info.scan_error = "no se detecto el puerto " + config.port;
        }
        state->set_board(info);
        return;
    }

    info.present = true;
    info.port = chosen->string_or("address");
    info.protocol = chosen->string_or("protocol");
    info.protocol_label = chosen->string_or("protocol_label");

    if (const JsonValue* properties = chosen->find("properties")) {
        info.vid = properties->string_or("vid");
        info.pid = properties->string_or("pid");
        info.serial = properties->string_or("serialNumber");
    }

    // arduino-cli includes the recognized board when it knows the port; clones
    // often come back with no matching_boards at all.
    if (const JsonValue* matching = chosen->find("matching_boards");
        matching != nullptr && matching->is_array() && !matching->items().empty()) {
        info.matching_board = matching->items().front().string_or("name");
        info.matching_fqbn = matching->items().front().string_or("fqbn");
    }

    info.can_read = access(info.port.c_str(), R_OK) == 0;
    info.can_write = access(info.port.c_str(), W_OK) == 0;

    state->set_board(info);
}

} // namespace gatu
