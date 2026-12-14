#include "SketchRepository.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <system_error>
#include <vector>

namespace gatu {

namespace {

std::string lower_copy(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

std::string sanitize_name(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) || c == '_' || c == '-') {
            result.push_back(c);
        } else {
            result.push_back('_');
        }
    }
    if (result.empty()) result = "sketch";
    return result;
}

std::string short_hash(const std::string& text) {
    const std::uint64_t value = static_cast<std::uint64_t>(std::hash<std::string>{}(text));
    const char* digits = "0123456789abcdef";
    std::string out;
    for (int shift = 60; shift >= 0; shift -= 4) {
        out.push_back(digits[(value >> shift) & 0xF]);
    }
    return out.substr(0, 8);
}

bool copy_file(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code code;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, code);
    if (code) {
        error = "no se pudo copiar " + from.string() + ": " + code.message();
        return false;
    }
    return true;
}

std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

// Detecta definiciones al estilo Arduino: "void setup(" / "void loop(".
// Es una heuristica de texto, suficiente para separar el archivo principal
// de los helpers que solo implementan funciones.
bool has_definition(const fs::path& path, const std::string& name) {
    const std::string text = read_text(path);
    if (text.empty()) return false;

    const std::string needle = "void " + name;
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        std::size_t cursor = pos + needle.size();
        while (cursor < text.size() &&
               std::isspace(static_cast<unsigned char>(text[cursor]))) {
            ++cursor;
        }
        if (cursor < text.size() && text[cursor] == '(') return true;
        pos += needle.size();
    }
    return false;
}

bool has_setup_loop(const fs::path& path) {
    return has_definition(path, "setup") && has_definition(path, "loop");
}

bool is_header(const fs::path& path) {
    const std::string extension = lower_copy(path.extension().string());
    return extension == ".h" || extension == ".hpp";
}

bool is_cpp_source(const fs::path& path) {
    const std::string extension = lower_copy(path.extension().string());
    return extension == ".cpp" || extension == ".cc" || extension == ".c";
}

} // namespace

PreparedSketch prepare_sketch(const fs::path& source, const fs::path& cache_directory) {
    PreparedSketch result;

    std::error_code code;
    if (!fs::is_regular_file(source, code) || code) {
        result.error = "no es un archivo: " + source.string();
        return result;
    }

    const std::string extension = lower_copy(source.extension().string());
    if (extension != ".ino" && extension != ".cpp") {
        result.error = "solo se pueden cargar .ino o .cpp: " + source.filename().string();
        return result;
    }

    const std::string stem = source.stem().string();
    if (stem.empty()) {
        result.error = "el archivo no tiene nombre";
        return result;
    }

    const std::string sketch_name = sanitize_name(stem);
    // arduino-cli requires the sketch folder and the main .ino to share a name.
    // The hash lives in the parent folder, so two sources with the same name do
    // not collide without breaking that rule.
    const fs::path container =
        cache_directory / "sketches" / (sketch_name + "-" + short_hash(source.string()));
    const fs::path target = container / sketch_name;
    const fs::path main_file = target / (sketch_name + ".ino");

    // Clasificar los hermanos antes de copiar nada.
    std::vector<fs::path> headers;
    std::vector<fs::path> ino_tabs;
    std::vector<fs::path> cpp_sources;

    for (const fs::directory_entry& entry :
         fs::directory_iterator(source.parent_path(), code)) {
        if (code) break;
        if (!entry.is_regular_file()) continue;

        const fs::path& path = entry.path();
        if (path == source) continue;

        if (is_header(path)) {
            headers.push_back(path);
        } else if (extension == ".ino" && lower_copy(path.extension().string()) == ".ino") {
            ino_tabs.push_back(path);
        } else if (is_cpp_source(path)) {
            cpp_sources.push_back(path);
        }
    }
    if (code) {
        result.error = "no se pudo leer la carpeta " + source.parent_path().string() +
                       ": " + code.message();
        return result;
    }

    // ¿El .ino ya tiene setup()/loop()? Puede ser el principal o una pestaña
    // cualquiera; se revisan el seleccionado y las pestañas que viajan.
    bool ino_has_main = false;
    if (extension == ".ino") {
        ino_has_main = has_setup_loop(source);
        for (const fs::path& tab : ino_tabs) {
            if (has_setup_loop(tab)) {
                ino_has_main = true;
                break;
            }
        }
    }

    // Un .cpp seleccionado se convierte en el .ino principal. Si no define
    // setup()/loop(), es un helper: no se puede compilar solo.
    if (extension == ".cpp" && !has_setup_loop(source)) {
        result.error = "el .cpp seleccionado no define setup()/loop(); "
                       "seleccioná el archivo principal o el .ino del sketch";
        return result;
    }

    // Si el .ino es un wrapper, el principal tiene que ser un .cpp hermano.
    std::vector<fs::path> main_cpps;
    if (extension == ".ino" && !ino_has_main) {
        for (const fs::path& cpp : cpp_sources) {
            if (has_setup_loop(cpp)) main_cpps.push_back(cpp);
        }
        if (main_cpps.empty()) {
            result.error = "el .ino no define setup()/loop() y no encontré un .cpp "
                           "principal en la misma carpeta";
            return result;
        }
        if (main_cpps.size() > 1) {
            result.error = "hay varios .cpp con setup()/loop(); "
                           "seleccioná el principal para no mezclar sketches";
            return result;
        }
    }

    fs::remove_all(target, code);
    code.clear();
    fs::create_directories(target, code);
    if (code) {
        result.error = "no se pudo crear " + target.string() + ": " + code.message();
        return result;
    }

    if (!copy_file(source, main_file, result.error)) return result;
    result.log = "copiado " + source.filename().string() + " -> " + main_file.string() + "\n";

    // Headers: siempre viajan con el sketch.
    for (const fs::path& header : headers) {
        if (!copy_file(header, target / header.filename(), result.error)) return result;
        result.log += "copiado " + header.filename().string() + "\n";
    }

    // Pestañas .ino del mismo sketch (solo si se seleccionó un .ino).
    if (extension == ".ino") {
        for (const fs::path& tab : ino_tabs) {
            if (!copy_file(tab, target / tab.filename(), result.error)) return result;
            result.log += "copiado " + tab.filename().string() + "\n";
        }
    }

    // .cpp/.c hermanos:
    // - helpers sin setup()/loop(): siempre.
    // - si el .ino es wrapper, el único .cpp principal.
    // - si el .ino ya tiene main, los .cpp con setup()/loop() son sketches
    //   independientes y no se copian.
    for (const fs::path& cpp : cpp_sources) {
        const bool is_main = has_setup_loop(cpp);
        const bool copy = !is_main || (extension == ".ino" && !ino_has_main);
        if (!copy) continue;
        if (!copy_file(cpp, target / cpp.filename(), result.error)) return result;
        result.log += "copiado " + cpp.filename().string() + "\n";
    }

    result.ok = true;
    result.directory = target;
    result.name = sketch_name;
    return result;
}

} // namespace gatu
