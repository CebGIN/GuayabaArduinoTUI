#include "BoardProfiles.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "Config.hpp"

namespace gatu {

namespace {

namespace fs = std::filesystem;

std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lower_ascii(const std::string& text) {
    std::string out = text;
    for (char& ch : out) {
        const unsigned char value = static_cast<unsigned char>(ch);
        ch = static_cast<char>(std::tolower(value));
    }
    return out;
}

bool alias_equals(const std::string& a, const std::string& b) {
    return lower_ascii(trim(a)) == lower_ascii(trim(b));
}

bool valid_alias_text(const std::string& alias) {
    const std::string cleaned = trim(alias);
    if (cleaned.empty()) return false;
    if (cleaned.size() > 40) return false;
    for (char ch : cleaned) {
        const unsigned char value = static_cast<unsigned char>(ch);
        if (value < 0x20 || value == 0x7f) return false;
        if (ch == '"' || ch == '[' || ch == ']' || ch == '=') return false;
    }
    return true;
}

bool valid_fqbn_text(const std::string& fqbn) {
    const std::string cleaned = trim(fqbn);
    if (cleaned.empty()) return false;
    if (cleaned.find(':') == std::string::npos) return false;
    for (char ch : cleaned) {
        const unsigned char value = static_cast<unsigned char>(ch);
        if (value <= 0x20 || value == 0x7f) return false;
    }
    return true;
}

std::string unquote_value(const std::string& raw) {
    const std::string value = trim(raw);
    if (value.size() < 2 || value.front() != '"' || value.back() != '"') return value;
    std::string out;
    out.reserve(value.size() - 2);
    for (std::size_t i = 1; i + 1 < value.size(); ++i) {
        if (value[i] == '\\' && i + 2 < value.size()) {
            const char next = value[i + 1];
            if (next == '"' || next == '\\') {
                out.push_back(next);
                ++i;
                continue;
            }
        }
        out.push_back(value[i]);
    }
    return out;
}

std::string quote_value(const std::string& value) {
    if (value.empty()) return {};
    bool needs_quotes = false;
    for (char ch : value) {
        if (ch == ' ' || ch == '\t' || ch == '#' || ch == ';' || ch == '"') {
            needs_quotes = true;
            break;
        }
    }
    if (!needs_quotes) return value;
    std::string out = "\"";
    for (char ch : value) {
        if (ch == '"' || ch == '\\') out.push_back('\\');
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

void normalize_profile(BoardProfile& profile) {
    profile.alias = trim(profile.alias);
    profile.fqbn = trim(profile.fqbn);
    profile.board_name = trim(profile.board_name);
    profile.vid = normalize_hardware_id(profile.vid);
    profile.pid = normalize_hardware_id(profile.pid);
    profile.serial = trim(profile.serial);
    profile.by_path = trim(profile.by_path);
}

bool commit_profile(const BoardProfile& profile,
                    std::vector<BoardProfile>& parsed,
                    std::vector<std::string>* warnings) {
    BoardProfile cleaned = profile;
    normalize_profile(cleaned);
    if (!valid_alias_text(cleaned.alias)) {
        if (warnings != nullptr) {
            warnings->push_back("perfil con alias invalido: " + cleaned.alias);
        }
        return false;
    }
    if (!valid_fqbn_text(cleaned.fqbn)) {
        if (warnings != nullptr) {
            warnings->push_back("perfil \"" + cleaned.alias + "\": FQBN invalido o vacio");
        }
        return false;
    }
    for (const BoardProfile& existing : parsed) {
        if (alias_equals(existing.alias, cleaned.alias)) {
            if (warnings != nullptr) {
                warnings->push_back("perfil duplicado \"" + cleaned.alias + "\": se ignora");
            }
            return false;
        }
    }
    parsed.push_back(std::move(cleaned));
    return true;
}

bool port_matches_serial(const BoardProfile& profile, const DetectedPort& port) {
    if (profile.serial.empty() || port.serial.empty()) return false;
    return lower_ascii(trim(profile.serial)) == lower_ascii(trim(port.serial));
}

bool port_matches_vid_pid(const BoardProfile& profile, const DetectedPort& port) {
    if (profile.vid.empty() || profile.pid.empty()) return false;
    if (port.vid.empty() || port.pid.empty()) return false;
    return normalize_hardware_id(profile.vid) == normalize_hardware_id(port.vid)
        && normalize_hardware_id(profile.pid) == normalize_hardware_id(port.pid);
}

bool port_matches_by_path(const BoardProfile& profile, const DetectedPort& port) {
    if (profile.by_path.empty() || port.by_path.empty()) return false;
    return trim(profile.by_path) == trim(port.by_path);
}

bool compatible_candidate(const BoardProfile& profile, const DetectedPort& port) {
    const bool has_vid_pid = !profile.vid.empty() && !profile.pid.empty();
    const bool has_serial = !profile.serial.empty();

    if (!has_vid_pid && !has_serial) {
        // Perfil antiguo o minimo: solo se puede reconocer por ruta USB.
        return port_matches_by_path(profile, port);
    }
    if (!has_vid_pid) {
        // Perfil solo con serial: no se puede caer a VID/PID.
        return port_matches_serial(profile, port);
    }

    if (!port_matches_vid_pid(profile, port)) return false;

    if (has_serial) {
        // Un serial distinto identifica otra unidad aunque el VID/PID coincida.
        if (!port.serial.empty() && !port_matches_serial(profile, port)) return false;
        // Si el puerto actual no reporta serial, se acepta por VID/PID.
    }
    return true;
}

std::vector<std::string> candidate_addresses(const std::vector<const DetectedPort*>& ports) {
    std::vector<std::string> addresses;
    addresses.reserve(ports.size());
    for (const DetectedPort* port : ports) {
        if (std::find(addresses.begin(), addresses.end(), port->address) == addresses.end()) {
            addresses.push_back(port->address);
        }
    }
    return addresses;
}

ProfilePortResolution resolve_candidates(const BoardProfile& profile,
                                         const std::vector<const DetectedPort*>& ports) {
    ProfilePortResolution result;
    if (ports.empty()) return result;

    if (ports.size() == 1) {
        result.state = ProfilePortState::Matched;
        result.address = ports.front()->address;
        return result;
    }

    std::vector<const DetectedPort*> by_path_matches;
    for (const DetectedPort* port : ports) {
        if (port_matches_by_path(profile, *port)) by_path_matches.push_back(port);
    }
    if (by_path_matches.size() == 1) {
        result.state = ProfilePortState::Matched;
        result.address = by_path_matches.front()->address;
        return result;
    }

    result.state = ProfilePortState::Ambiguous;
    result.candidates = candidate_addresses(ports);
    return result;
}

} // namespace

std::string normalize_hardware_id(const std::string& value) {
    std::string cleaned = lower_ascii(trim(value));
    if (cleaned.rfind("0x", 0) == 0) cleaned = cleaned.substr(2);
    return cleaned;
}

bool profile_alias_error(const std::string& alias, std::string* error) {
    const std::string cleaned = trim(alias);
    if (cleaned.empty()) {
        if (error != nullptr) *error = "El alias no puede estar vacio";
        return true;
    }
    if (cleaned.size() > 40) {
        if (error != nullptr) *error = "Alias demasiado largo (maximo 40 caracteres)";
        return true;
    }
    for (char ch : cleaned) {
        const unsigned char value = static_cast<unsigned char>(ch);
        if (value < 0x20 || value == 0x7f) {
            if (error != nullptr) *error = "El alias contiene caracteres de control";
            return true;
        }
        if (ch == '"' || ch == '[' || ch == ']' || ch == '=') {
            if (error != nullptr) {
                *error = "El alias no puede contener comillas ni [ ] =";
            }
            return true;
        }
    }
    return false;
}

bool profile_fqbn_error(const std::string& fqbn, std::string* error) {
    const std::string cleaned = trim(fqbn);
    if (cleaned.empty()) {
        if (error != nullptr) *error = "FQBN vacio: usa proveedor:arquitectura:placa";
        return true;
    }
    if (cleaned.find(':') == std::string::npos
        || cleaned.find_first_of(" \t\r\n") != std::string::npos) {
        if (error != nullptr) *error = "FQBN invalido: usa proveedor:arquitectura:placa";
        return true;
    }
    return false;
}

bool parse_profiles_ini(const std::string& text,
                        std::vector<BoardProfile>& out,
                        std::vector<std::string>* warnings) {
    std::vector<BoardProfile> parsed;
    BoardProfile current;
    bool in_profile = false;

    auto warn = [warnings](const std::string& message) {
        if (warnings != nullptr) warnings->push_back(message);
    };

    auto finish_current = [&]() {
        if (!in_profile) return;
        commit_profile(current, parsed, warnings);
        current = BoardProfile{};
        in_profile = false;
    };

    std::istringstream stream(text);
    std::string line;
    int line_number = 0;
    while (std::getline(stream, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#' || cleaned[0] == ';') continue;

        if (cleaned.front() == '[') {
            if (cleaned.back() != ']') {
                warn("perfil linea " + std::to_string(line_number)
                     + ": seccion sin cerrar");
                continue;
            }
            finish_current();
            const std::string inner = trim(cleaned.substr(1, cleaned.size() - 2));
            static const std::string prefix = "perfil \"";
            if (inner.size() > prefix.size() + 1 && inner.rfind(prefix, 0) == 0
                && inner.back() == '"') {
                current = BoardProfile{};
                current.alias = inner.substr(prefix.size(),
                                             inner.size() - prefix.size() - 1);
                in_profile = true;
            } else {
                warn("perfil linea " + std::to_string(line_number)
                     + ": seccion desconocida (esperado [perfil \"alias\"])");
            }
            continue;
        }

        const std::size_t equals = cleaned.find('=');
        if (equals == std::string::npos) {
            warn("perfil linea " + std::to_string(line_number) + ": falta '='");
            continue;
        }
        if (!in_profile) {
            warn("perfil linea " + std::to_string(line_number)
                 + ": clave fuera de una seccion");
            continue;
        }
        const std::string key = trim(cleaned.substr(0, equals));
        const std::string value = unquote_value(cleaned.substr(equals + 1));
        if (key == "fqbn") current.fqbn = value;
        else if (key == "nombre") current.board_name = value;
        else if (key == "vid") current.vid = value;
        else if (key == "pid") current.pid = value;
        else if (key == "serial") current.serial = value;
        else if (key == "by_path") current.by_path = value;
        else {
            warn("perfil linea " + std::to_string(line_number)
                 + ": clave desconocida '" + key + "'");
        }
    }
    finish_current();

    out = std::move(parsed);
    return true;
}

std::string format_profiles_ini(const std::vector<BoardProfile>& profiles) {
    std::ostringstream out;
    out << "# GuayabaArduinoTUI - perfiles de placas guardadas\n"
        << "# Cada perfil identifica la placa por sus datos USB, no por el puerto.\n";
    for (std::size_t index = 0; index < profiles.size(); ++index) {
        const BoardProfile& profile = profiles[index];
        out << "\n[perfil \"" << trim(profile.alias) << "\"]\n";
        out << "fqbn = " << quote_value(trim(profile.fqbn)) << "\n";
        if (!profile.board_name.empty()) {
            out << "nombre = " << quote_value(trim(profile.board_name)) << "\n";
        }
        if (!normalize_hardware_id(profile.vid).empty()) {
            out << "vid = " << normalize_hardware_id(profile.vid) << "\n";
        }
        if (!normalize_hardware_id(profile.pid).empty()) {
            out << "pid = " << normalize_hardware_id(profile.pid) << "\n";
        }
        if (!profile.serial.empty()) {
            out << "serial = " << quote_value(trim(profile.serial)) << "\n";
        }
        if (!profile.by_path.empty()) {
            out << "by_path = " << quote_value(trim(profile.by_path)) << "\n";
        }
    }
    return out.str();
}

ProfilePortResolution resolve_profile_port(
    const BoardProfile& profile,
    const std::vector<DetectedPort>& ports) {
    BoardProfile normalized = profile;
    normalize_profile(normalized);

    // 1) Coincidencia fuerte: serial + VID/PID.
    if (!normalized.serial.empty()) {
        std::vector<const DetectedPort*> strong;
        const bool has_vid_pid = !normalized.vid.empty() && !normalized.pid.empty();
        for (const DetectedPort& port : ports) {
            if (!port_matches_serial(normalized, port)) continue;
            if (has_vid_pid && !port_matches_vid_pid(normalized, port)) continue;
            strong.push_back(&port);
        }
        if (!strong.empty()) return resolve_candidates(normalized, strong);
    }

    // 2) Candidatos por VID/PID (respetando un serial distinto si lo hay).
    std::vector<const DetectedPort*> candidates;
    for (const DetectedPort& port : ports) {
        if (compatible_candidate(normalized, port)) candidates.push_back(&port);
    }
    return resolve_candidates(normalized, candidates);
}

void fill_usb_by_path(std::vector<DetectedPort>& ports,
                      const std::string& by_path_dir) {
    if (ports.empty()) return;
    std::error_code code;
    const fs::path dir(by_path_dir);
    if (!fs::is_directory(dir, code) || code) return;

    std::vector<std::pair<std::string, std::string>> links;
    for (const fs::directory_entry& entry : fs::directory_iterator(dir, code)) {
        if (code) break;
        if (!entry.is_symlink(code) || code) {
            code.clear();
            continue;
        }
        std::error_code link_code;
        const fs::path target = fs::read_symlink(entry.path(), link_code);
        if (link_code) continue;
        const std::string target_name = target.filename().string();
        if (target_name.empty()) continue;
        links.emplace_back(entry.path().filename().string(), target_name);
    }

    for (DetectedPort& port : ports) {
        if (!port.by_path.empty()) continue;
        const std::string port_name = fs::path(port.address).filename().string();
        for (const auto& link : links) {
            if (link.second == port_name) {
                port.by_path = link.first;
                break;
            }
        }
    }
}

BoardProfiles::BoardProfiles(std::string path) : path_(std::move(path)) {}

const BoardProfile* BoardProfiles::find(const std::string& alias) const {
    const std::string wanted = trim(alias);
    if (wanted.empty()) return nullptr;
    for (const BoardProfile& profile : profiles_) {
        if (alias_equals(profile.alias, wanted)) return &profile;
    }
    return nullptr;
}

void BoardProfiles::load(std::vector<std::string>* warnings) {
    profiles_.clear();
    std::ifstream file(path_);
    if (!file.is_open()) return;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    parse_profiles_ini(buffer.str(), profiles_, warnings);
}

bool BoardProfiles::write_candidate(const std::vector<BoardProfile>& candidate,
                                    std::string* error) const {
    const fs::path target(path_);
    std::error_code code;
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), code);
        if (code) {
            if (error != nullptr) {
                *error = "no se pudo crear " + target.parent_path().string()
                    + ": " + code.message();
            }
            return false;
        }
    }

    const fs::path temporary(path_ + ".tmp");
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file.is_open()) {
            if (error != nullptr) *error = "no se pudo escribir " + temporary.string();
            return false;
        }
        file << format_profiles_ini(candidate);
        file.flush();
        if (!file.good()) {
            if (error != nullptr) *error = "fallo al escribir " + temporary.string();
            fs::remove(temporary, code);
            return false;
        }
    }

    fs::rename(temporary, target, code);
    if (code) {
        if (error != nullptr) {
            *error = "no se pudo reemplazar " + target.string() + ": " + code.message();
        }
        fs::remove(temporary, code);
        return false;
    }
    return true;
}

bool BoardProfiles::upsert(BoardProfile profile, std::string* error) {
    std::string validation_error;
    if (profile_alias_error(profile.alias, &validation_error)) {
        if (error != nullptr) *error = validation_error;
        return false;
    }
    if (profile_fqbn_error(profile.fqbn, &validation_error)) {
        if (error != nullptr) *error = validation_error;
        return false;
    }
    normalize_profile(profile);

    std::vector<BoardProfile> candidate = profiles_;
    bool replaced = false;
    for (BoardProfile& existing : candidate) {
        if (alias_equals(existing.alias, profile.alias)) {
            existing = profile;
            replaced = true;
            break;
        }
    }
    if (!replaced) candidate.push_back(profile);

    if (!write_candidate(candidate, error)) return false;
    profiles_ = std::move(candidate);
    return true;
}

bool BoardProfiles::rename(const std::string& old_alias,
                           const std::string& new_alias,
                           std::string* error) {
    std::string validation_error;
    if (profile_alias_error(new_alias, &validation_error)) {
        if (error != nullptr) *error = validation_error;
        return false;
    }
    const std::string cleaned_new = trim(new_alias);
    std::size_t target_index = profiles_.size();
    for (std::size_t index = 0; index < profiles_.size(); ++index) {
        if (alias_equals(profiles_[index].alias, old_alias)) {
            target_index = index;
            break;
        }
    }
    if (target_index == profiles_.size()) {
        if (error != nullptr) *error = "no existe el perfil \"" + trim(old_alias) + "\"";
        return false;
    }
    for (std::size_t index = 0; index < profiles_.size(); ++index) {
        if (index != target_index && alias_equals(profiles_[index].alias, cleaned_new)) {
            if (error != nullptr) {
                *error = "ya existe un perfil con alias \"" + cleaned_new + "\"";
            }
            return false;
        }
    }

    std::vector<BoardProfile> candidate = profiles_;
    candidate[target_index].alias = cleaned_new;
    if (!write_candidate(candidate, error)) return false;
    profiles_ = std::move(candidate);
    return true;
}

bool BoardProfiles::remove(const std::string& alias, std::string* error) {
    std::size_t target_index = profiles_.size();
    for (std::size_t index = 0; index < profiles_.size(); ++index) {
        if (alias_equals(profiles_[index].alias, alias)) {
            target_index = index;
            break;
        }
    }
    if (target_index == profiles_.size()) {
        if (error != nullptr) *error = "no existe el perfil \"" + trim(alias) + "\"";
        return false;
    }

    std::vector<BoardProfile> candidate = profiles_;
    candidate.erase(candidate.begin() + static_cast<std::ptrdiff_t>(target_index));
    if (!write_candidate(candidate, error)) return false;
    profiles_ = std::move(candidate);
    return true;
}

} // namespace gatu
