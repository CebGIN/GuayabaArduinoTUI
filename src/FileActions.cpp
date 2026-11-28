#include "FileActions.hpp"

#include <cctype>
#include <fstream>
#include <system_error>
#include <vector>

namespace gatu {

namespace {

bool valid_name(const std::string& name, bool sketch_rules, std::string* error) {
    if (name.empty()) {
        if (error != nullptr) *error = "el nombre esta vacio";
        return false;
    }
    if (name.size() > 64) {
        if (error != nullptr) *error = "el nombre es demasiado largo (maximo 64)";
        return false;
    }
    if (name == "." || name == "..") {
        if (error != nullptr) *error = "nombre reservado";
        return false;
    }

    for (std::size_t index = 0; index < name.size(); ++index) {
        const unsigned char c = static_cast<unsigned char>(name[index]);
        const bool alnum = std::isalnum(c) != 0;
        const bool extra = c == '_' || c == '-';
        if (!alnum && !extra) {
            if (error != nullptr) *error = "solo letras, numeros, '_' y '-'";
            return false;
        }
        if (index == 0 && sketch_rules && !alnum) {
            if (error != nullptr) *error = "el nombre debe empezar con letra o numero";
            return false;
        }
    }
    return true;
}

bool is_within(const fs::path& child, const fs::path& parent) {
    std::error_code code;
    const fs::path normalized_child = fs::weakly_canonical(child, code);
    if (code) return false;
    code.clear();
    const fs::path normalized_parent = fs::weakly_canonical(parent, code);
    if (code) return false;

    if (normalized_child == normalized_parent) return true;

    auto child_it = normalized_child.begin();
    for (auto parent_it = normalized_parent.begin();
         parent_it != normalized_parent.end(); ++parent_it, ++child_it) {
        if (parent_it->empty()) continue;
        if (child_it == normalized_child.end() || *child_it != *parent_it) return false;
    }
    return true;
}

bool write_file(const fs::path& path, const std::string& contents, std::string& error) {
    std::ofstream file(path, std::ios::trunc);
    if (!file.is_open()) {
        error = "no se pudo escribir " + path.string();
        return false;
    }
    file << contents;
    file.flush();
    if (!file.good()) {
        error = "fallo al escribir " + path.string();
        return false;
    }
    return true;
}

bool move_path(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code code;
    fs::rename(from, to, code);
    if (code) {
        error = "no se pudo mover " + from.filename().string() + ": " + code.message();
        return false;
    }
    return true;
}

FileActionResult failure(const std::string& error) {
    FileActionResult result;
    result.error = error;
    return result;
}

} // namespace

bool is_valid_sketch_name(const std::string& name, std::string* error) {
    return valid_name(name, true, error);
}

bool is_valid_file_name(const std::string& name, std::string* error) {
    return valid_name(name, false, error);
}

bool is_known_template(const std::string& key) {
    return key == "blink" || key == "serial" || key == "empty";
}

std::string sketch_template(const std::string& key) {
    if (key == "blink") {
        return "// Parpadeo del LED integrado.\n"
               "// Cambia el pin si tu placa usa otro.\n\n"
               "void setup() {\n"
               "    pinMode(LED_BUILTIN, OUTPUT);\n"
               "}\n\n"
               "void loop() {\n"
               "    digitalWrite(LED_BUILTIN, HIGH);\n"
               "    delay(500);\n"
               "    digitalWrite(LED_BUILTIN, LOW);\n"
               "    delay(500);\n"
               "}\n";
    }
    if (key == "serial") {
        return "// Escribe en el monitor serie una vez por segundo.\n\n"
               "void setup() {\n"
               "    Serial.begin(9600);\n"
               "    Serial.println(\"listo\");\n"
               "}\n\n"
               "void loop() {\n"
               "    Serial.print(\"millis = \");\n"
               "    Serial.println(millis());\n"
               "    delay(1000);\n"
               "}\n";
    }
    return "void setup() {\n"
           "}\n\n"
           "void loop() {\n"
           "}\n";
}

FileActionResult create_sketch(const fs::path& parent, const std::string& name,
                               const std::string& template_key) {
    std::string error;
    if (!is_valid_sketch_name(name, &error)) return failure(error);
    if (!is_known_template(template_key)) return failure("plantilla desconocida");

    std::error_code code;
    if (!fs::is_directory(parent, code) || code) {
        return failure("no es una carpeta: " + parent.string());
    }

    const fs::path folder = parent / name;
    if (fs::exists(folder, code)) return failure("ya existe " + folder.string());

    fs::create_directories(folder, code);
    if (code) return failure("no se pudo crear " + folder.string() + ": " + code.message());

    const fs::path main_file = folder / (name + ".ino");
    if (!write_file(main_file, sketch_template(template_key), error)) {
        fs::remove_all(folder, code);
        return failure(error);
    }

    FileActionResult result;
    result.ok = true;
    result.path = main_file;
    return result;
}

fs::path sketch_folder_for(const fs::path& path) {
    std::error_code code;

    if (fs::is_directory(path, code) && !code) {
        const fs::path main_file = path / (path.filename().string() + ".ino");
        if (fs::is_regular_file(main_file, code) && !code) return path;
        return {};
    }

    if (fs::is_regular_file(path, code) && !code && path.extension() == ".ino") {
        const fs::path parent = path.parent_path();
        const fs::path main_file = parent / (parent.filename().string() + ".ino");
        if (fs::equivalent(path, main_file, code) && !code) return parent;
    }
    return {};
}

FileActionResult duplicate_path(const fs::path& path, const std::string& new_name) {
    std::string error;
    if (!is_valid_file_name(new_name, &error)) return failure(error);

    std::error_code code;
    if (!fs::exists(path, code)) return failure("no existe " + path.string());

    const fs::path folder = sketch_folder_for(path);
    if (!folder.empty()) {
        const fs::path target = folder.parent_path() / new_name;
        if (fs::exists(target, code)) return failure("ya existe " + target.string());

        fs::copy(folder, target, fs::copy_options::recursive, code);
        if (code) return failure("no se pudo copiar la carpeta: " + code.message());

        const fs::path old_main = target / (folder.filename().string() + ".ino");
        const fs::path new_main = target / (new_name + ".ino");
        if (fs::exists(old_main, code) && !move_path(old_main, new_main, error)) {
            fs::remove_all(target, code);
            return failure(error);
        }

        FileActionResult result;
        result.ok = true;
        result.path = new_main;
        return result;
    }

    if (fs::is_directory(path, code) && !code) {
        return failure("solo se duplican sketches o archivos");
    }

    const std::string extension = path.extension().string();
    const fs::path target = path.parent_path() / (new_name + extension);
    if (fs::exists(target, code)) return failure("ya existe " + target.string());

    fs::copy_file(path, target, fs::copy_options::none, code);
    if (code) return failure("no se pudo copiar: " + code.message());

    FileActionResult result;
    result.ok = true;
    result.path = target;
    return result;
}

FileActionResult rename_path(const fs::path& path, const std::string& new_name) {
    std::string error;
    if (!is_valid_file_name(new_name, &error)) return failure(error);

    std::error_code code;
    if (!fs::exists(path, code)) return failure("no existe " + path.string());

    const fs::path folder = sketch_folder_for(path);
    if (!folder.empty()) {
        const fs::path target = folder.parent_path() / new_name;
        if (fs::exists(target, code)) return failure("ya existe " + target.string());

        if (!move_path(folder, target, error)) return failure(error);

        const fs::path old_main = target / (folder.filename().string() + ".ino");
        const fs::path new_main = target / (new_name + ".ino");
        if (fs::exists(old_main, code) && !move_path(old_main, new_main, error)) {
            // Best effort: put the folder back where it was.
            std::error_code ignored;
            fs::rename(target, folder, ignored);
            return failure(error);
        }

        FileActionResult result;
        result.ok = true;
        result.path = new_main;
        return result;
    }

    if (fs::is_directory(path, code) && !code) {
        const fs::path target = path.parent_path() / new_name;
        if (fs::exists(target, code)) return failure("ya existe " + target.string());
        if (!move_path(path, target, error)) return failure(error);

        FileActionResult result;
        result.ok = true;
        result.path = target;
        return result;
    }

    const fs::path target = path.parent_path() / (new_name + path.extension().string());
    if (fs::exists(target, code)) return failure("ya existe " + target.string());
    if (!move_path(path, target, error)) return failure(error);

    FileActionResult result;
    result.ok = true;
    result.path = target;
    return result;
}

FileActionResult remove_path(const fs::path& path, const fs::path& root) {
    std::error_code code;
    if (!fs::exists(path, code)) return failure("no existe " + path.string());
    if (!is_within(path, root)) return failure("la ruta esta fuera de la raiz");
    if (fs::equivalent(path, root, code) && !code) {
        return failure("no se puede borrar la raiz");
    }

    const bool directory = fs::is_directory(path, code) && !code;
    if (directory) {
        fs::remove_all(path, code);
    } else {
        fs::remove(path, code);
    }
    if (code) return failure("no se pudo borrar: " + code.message());

    FileActionResult result;
    result.ok = true;
    result.path = path;
    return result;
}

std::string suggest_copy_name(const fs::path& path) {
    const fs::path folder = sketch_folder_for(path);
    const fs::path base = folder.empty() ? path : folder;
    const std::string stem = base.stem().string();

    const bool is_sketch = !folder.empty();
    const std::string extension = is_sketch ? std::string() : path.extension().string();

    std::error_code code;
    std::string candidate = stem + "_copia";
    for (int attempt = 2; attempt < 1000; ++attempt) {
        const fs::path target = base.parent_path() / (candidate + extension);
        if (!fs::exists(target, code)) return candidate;
        candidate = stem + "_copia" + std::to_string(attempt);
    }
    return stem + "_copia";
}

} // namespace gatu
