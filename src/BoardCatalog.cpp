#include "BoardCatalog.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <unordered_set>
#include <utility>

#include "Config.hpp"
#include "Json.hpp"
#include "Process.hpp"

namespace gatu {

namespace {

namespace fs = std::filesystem;

// Minusculas ASCII y Latin-1 (À-Þ salvo ×). Los nombres de placa pueden traer
// tildes, asi que no basta con std::tolower byte a byte.
std::string lower_text(const std::string& text) {
    std::string lowered;
    lowered.reserve(text.size());
    for (std::size_t index = 0; index < text.size();) {
        const unsigned char byte = static_cast<unsigned char>(text[index]);
        if (byte < 0x80) {
            lowered += static_cast<char>(std::tolower(byte));
            ++index;
            continue;
        }

        if (byte == 0xC3 && index + 1 < text.size()) {
            const unsigned char next = static_cast<unsigned char>(text[index + 1]);
            if (next >= 0x80 && next <= 0x9E && next != 0x97) {
                lowered += static_cast<char>(0xC3);
                lowered += static_cast<char>(next + 0x20);
                index += 2;
                continue;
            }
        }

        lowered += text[index];
        ++index;
    }
    return lowered;
}

std::vector<std::string> query_tokens(const std::string& query) {
    std::vector<std::string> tokens;
    std::string current;
    for (char character : lower_text(query)) {
        if (std::isspace(static_cast<unsigned char>(character))) {
            if (!current.empty()) {
                tokens.push_back(std::move(current));
                current.clear();
            }
        } else {
            current += character;
        }
    }
    if (!current.empty()) tokens.push_back(std::move(current));
    return tokens;
}

bool all_tokens_in(const std::vector<std::string>& tokens, const std::string& text) {
    for (const std::string& token : tokens) {
        if (text.find(token) == std::string::npos) return false;
    }
    return true;
}

std::string first_line(const std::string& text) {
    std::string line = text.substr(0, text.find_first_of("\r\n"));
    const std::size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos) return {};
    const std::size_t end = line.find_last_not_of(" \t");
    return line.substr(start, end - start + 1);
}

std::string json_escape(const std::string& text) {
    static const char* const kHex = "0123456789abcdef";
    std::string escaped;
    escaped.reserve(text.size());
    for (char character : text) {
        const unsigned char byte = static_cast<unsigned char>(character);
        switch (byte) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (byte < 0x20) {
                escaped += "\\u00";
                escaped += kHex[byte >> 4];
                escaped += kHex[byte & 0x0F];
            } else {
                escaped += character;
            }
            break;
        }
    }
    return escaped;
}

// Cache reducida con el mismo esquema que listall (solo los campos utiles).
// La salida real de arduino-cli repite la lista de placas de cada plataforma en
// cada entrada y puede pesar decenas de MiB; guardarla tal cual haria lento
// cada arranque con cache fresca.
std::string serialize_board_catalog(const std::vector<BoardEntry>& entries) {
    std::string out = "{\"boards\":[";
    bool first = true;
    for (const BoardEntry& entry : entries) {
        if (entry.fqbn.empty()) continue;
        if (!first) out += ',';
        first = false;
        out += "{\"name\":\"";
        out += json_escape(entry.name);
        out += "\",\"fqbn\":\"";
        out += json_escape(entry.fqbn);
        out += "\",\"platform\":{\"metadata\":{\"id\":\"";
        out += json_escape(entry.platform);
        out += "\"},\"release\":{\"name\":\"";
        out += json_escape(entry.platform_name);
        out += "\",\"version\":\"";
        out += json_escape(entry.version);
        out += "\"}}}";
    }
    out += "]}\n";
    return out;
}

} // namespace

std::vector<BoardEntry> default_board_presets() {
    std::vector<BoardEntry> presets;

    auto add = [&presets](const char* name, const char* fqbn) {
        BoardEntry entry;
        entry.name = name;
        entry.fqbn = fqbn;
        entry.platform = "arduino:avr";
        entry.platform_name = "Arduino AVR Boards";
        entry.preset = true;
        presets.push_back(std::move(entry));
    };

    // El Nano con bootloader viejo no aparece como FQBN propio en listall; es
    // una opcion del Nano y por eso vive como preset.
    add("Arduino Nano (bootloader antiguo)", "arduino:avr:nano:cpu=atmega328old");
    add("Arduino Nano (bootloader nuevo)", "arduino:avr:nano");
    add("Arduino Uno", "arduino:avr:uno");
    add("Arduino Mega 2560", "arduino:avr:mega");
    return presets;
}

bool parse_board_catalog_json(const std::string& text, std::vector<BoardEntry>& out,
                              std::string* error) {
    out.clear();

    JsonValue document;
    std::string parse_error;
    if (!JsonValue::parse(text, document, &parse_error)) {
        if (error != nullptr) *error = "JSON invalido: " + parse_error;
        return false;
    }

    if (!document.is_object()) {
        if (error != nullptr) *error = "la respuesta no es un objeto JSON";
        return false;
    }

    const JsonValue* boards = document.find("boards");
    if (boards == nullptr || !boards->is_array()) {
        if (error != nullptr) *error = "la respuesta no trae la lista 'boards'";
        return false;
    }

    std::unordered_set<std::string> seen;
    for (const JsonValue& item : boards->items()) {
        if (!item.is_object()) continue;

        std::string fqbn = item.string_or("fqbn");
        if (fqbn.empty()) continue;
        if (!seen.insert(fqbn).second) continue;

        BoardEntry entry;
        entry.fqbn = std::move(fqbn);
        entry.name = item.string_or("name");
        if (entry.name.empty()) entry.name = entry.fqbn;

        const JsonValue* platform = item.find("platform");
        if (platform != nullptr && platform->is_object()) {
            const JsonValue* metadata = platform->find("metadata");
            if (metadata != nullptr && metadata->is_object()) {
                entry.platform = metadata->string_or("id");
            }

            const JsonValue* release = platform->find("release");
            if (release != nullptr && release->is_object()) {
                entry.platform_name = release->string_or("name");
                entry.version = release->string_or("version");
            }
        }

        out.push_back(std::move(entry));
    }

    return true;
}

std::string board_catalog_cache_path(const std::string& cache_dir) {
    const fs::path base = cache_dir.empty() ? fs::path(default_cache_dir()) : fs::path(cache_dir);
    return (base / "boards.json").string();
}

BoardCatalog::BoardCatalog(BoardCatalogOptions options) : options_(std::move(options)) {
    presets_ = default_board_presets();

    if (options_.cache_dir.empty()) options_.cache_dir = default_cache_dir();
    if (options_.timeout_ms <= 0) options_.timeout_ms = 20000;
    if (options_.ttl.count() < 0) options_.ttl = std::chrono::seconds(0);

    std::vector<BoardEntry> cached;
    bool fresh = false;
    if (load_cache(cached, fresh)) {
        catalog_ = std::move(cached);
        using_cache_ = true;
        last_updated_ = std::chrono::system_clock::now();
    }

    if (!fresh) refresh();
}

BoardCatalog::~BoardCatalog() {
    cancel_.store(true);
    if (worker_.joinable()) worker_.join();
}

void BoardCatalog::refresh() {
    std::lock_guard<std::mutex> spawn_lock(spawn_mutex_);
    if (loading_.load()) return;

    // El hilo anterior ya termino; recogerlo antes de reutilizar el slot.
    if (worker_.joinable()) worker_.join();

    {
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_.clear();
    }

    cancel_.store(false);
    loading_.store(true);
    try {
        worker_ = std::thread(&BoardCatalog::load_worker, this);
    } catch (...) {
        loading_.store(false);
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = "no se pudo iniciar la carga del catalogo de placas";
    }
}

void BoardCatalog::load_worker() {
    const std::vector<std::string> argv = {
        options_.arduino_cli,
        "board", "listall", "--format", "json",
    };

    // Cada placa repite la lista completa de su plataforma: con varios cores
    // instalados la salida real ronda las decenas de MiB. El limite por
    // defecto de run_process (512 KiB) la truncaria y el JSON no parsearia.
    constexpr std::size_t kMaxOutput = 64 * 1024 * 1024;
    const ProcessResult result =
        run_process(argv, options_.timeout_ms, &cancel_, {}, kMaxOutput);

    std::vector<BoardEntry> parsed;
    std::string error;
    bool ok = false;

    if (!result.spawned) {
        error = "arduino-cli no encontrado: " + result.spawn_error;
    } else if (result.cancelled) {
        // Cierre de la app: no hay nada que reportar.
    } else if (result.timed_out) {
        error = "arduino-cli board listall no respondio a tiempo";
    } else if (result.exit_code != 0) {
        error = "arduino-cli board listall fallo (exit "
            + std::to_string(result.exit_code) + ")";
        const std::string detail = first_line(result.output);
        if (!detail.empty()) error += ": " + detail;
    } else {
        std::string parse_error;
        if (!parse_board_catalog_json(result.output, parsed, &parse_error)) {
            error = "respuesta de arduino-cli no es JSON valido: " + parse_error;
        } else {
            ok = true;
        }
    }

    if (ok) {
        store_cache(parsed);
        std::lock_guard<std::mutex> lock(mutex_);
        catalog_ = std::move(parsed);
        using_cache_ = false;
        last_error_.clear();
        last_updated_ = std::chrono::system_clock::now();
    } else if (!result.cancelled) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = std::move(error);
    }

    loading_.store(false);
}

bool BoardCatalog::load_cache(std::vector<BoardEntry>& entries, bool& fresh) const {
    fresh = false;

    const fs::path path = cache_path();
    std::error_code error;
    const fs::file_time_type modified = fs::last_write_time(path, error);
    if (error) return false;

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return false;

    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    if (text.empty()) return false;

    std::vector<BoardEntry> parsed;
    if (!parse_board_catalog_json(text, parsed, nullptr)) return false;

    const auto ttl = std::chrono::duration_cast<fs::file_time_type::duration>(options_.ttl);
    const auto age = fs::file_time_type::clock::now() - modified;
    fresh = options_.ttl.count() > 0 && age <= ttl;

    entries = std::move(parsed);
    return true;
}

void BoardCatalog::store_cache(const std::vector<BoardEntry>& entries) const {
    const fs::path path = cache_path();
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) return;

    const std::string json = serialize_board_catalog(entries);
    const fs::path temporary = path.string() + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return;
        file.write(json.data(), static_cast<std::streamsize>(json.size()));
        file.flush();
        if (!file.good()) {
            file.close();
            fs::remove(temporary, error);
            return;
        }
    }

    fs::rename(temporary, path, error);
    if (error) fs::remove(temporary, error);
}

std::vector<BoardEntry> BoardCatalog::all() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return merged_locked();
}

std::vector<BoardEntry> BoardCatalog::search(const std::string& query) const {
    std::vector<BoardEntry> entries;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        entries = merged_locked();
    }

    const std::vector<std::string> tokens = query_tokens(query);
    if (tokens.empty()) return entries;

    std::vector<std::pair<int, BoardEntry>> ranked;
    ranked.reserve(entries.size());

    for (BoardEntry& entry : entries) {
        const std::string name = lower_text(entry.name);
        const std::string fqbn = lower_text(entry.fqbn);
        const std::string platform = lower_text(entry.platform);
        const std::string platform_name = lower_text(entry.platform_name);

        bool matched = true;
        for (const std::string& token : tokens) {
            if (name.find(token) == std::string::npos
                && fqbn.find(token) == std::string::npos
                && platform.find(token) == std::string::npos
                && platform_name.find(token) == std::string::npos) {
                matched = false;
                break;
            }
        }
        if (!matched) continue;

        int rank = 2;
        if (entry.preset) {
            rank = 0;
        } else if (all_tokens_in(tokens, name)) {
            rank = 1;
        }
        ranked.emplace_back(rank, std::move(entry));
    }

    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const auto& left, const auto& right) {
                         return left.first < right.first;
                     });

    std::vector<BoardEntry> results;
    results.reserve(ranked.size());
    for (auto& item : ranked) results.push_back(std::move(item.second));
    return results;
}

std::vector<BoardEntry> BoardCatalog::merged_locked() const {
    std::vector<BoardEntry> merged;
    merged.reserve(presets_.size() + catalog_.size());

    std::unordered_set<std::string> seen;
    seen.reserve(presets_.size() + catalog_.size());

    for (const BoardEntry& entry : presets_) {
        if (entry.fqbn.empty() || !seen.insert(entry.fqbn).second) continue;
        merged.push_back(entry);
    }
    for (const BoardEntry& entry : catalog_) {
        if (entry.fqbn.empty() || !seen.insert(entry.fqbn).second) continue;
        merged.push_back(entry);
    }

    return merged;
}

std::string BoardCatalog::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

bool BoardCatalog::using_cache() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return using_cache_;
}

std::chrono::system_clock::time_point BoardCatalog::last_updated() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_updated_;
}

} // namespace gatu
