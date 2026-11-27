#include "SketchRepository.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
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

    fs::remove_all(target, code);
    code.clear();
    fs::create_directories(target, code);
    if (code) {
        result.error = "no se pudo crear " + target.string() + ": " + code.message();
        return result;
    }

    if (!copy_file(source, main_file, result.error)) return result;
    result.log = "copiado " + source.filename().string() + " -> " + main_file.string() + "\n";

    // Headers always travel with the sketch: helper .h/.hpp is the only way a
    // .cpp in the folder can mean something.
    for (const fs::directory_entry& entry : fs::directory_iterator(source.parent_path(), code)) {
        if (code) break;
        if (!entry.is_regular_file()) continue;

        const fs::path& path = entry.path();
        if (path == source) continue;

        const std::string sibling_extension = lower_copy(path.extension().string());
        const bool header = sibling_extension == ".h" || sibling_extension == ".hpp";

        // A second .ino is a tab of the same sketch. Copying independent .ino
        // files would bring two setup()/loop() into one build, so only the
        // siblings of a selected .ino are treated as tabs.
        const bool tab = extension == ".ino" && sibling_extension == ".ino";

        if (!header && !tab) continue;

        const fs::path destination = target / path.filename();
        if (!copy_file(path, destination, result.error)) return result;
        result.log += "copiado " + path.filename().string() + "\n";
    }

    result.ok = true;
    result.directory = target;
    result.name = sketch_name;
    return result;
}

} // namespace gatu
