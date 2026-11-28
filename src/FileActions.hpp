#ifndef GUAYABA_ARDUINO_TUI_FILEACTIONS_HPP
#define GUAYABA_ARDUINO_TUI_FILEACTIONS_HPP

#include <filesystem>
#include <string>

namespace gatu {

namespace fs = std::filesystem;

struct FileActionResult {
    bool ok = false;
    fs::path path;
    std::string error;
};

// Arduino sketch names: start with a letter or digit; letters, digits, '_' and
// '-' afterwards. Spaces and dots are rejected because arduino-cli rejects them.
bool is_valid_sketch_name(const std::string& name, std::string* error);

// Names accepted by the new/duplicate/rename dialogs. Also refuses path
// separators and "."/"..".
bool is_valid_file_name(const std::string& name, std::string* error);

// Known template keys: "blink", "serial", "empty".
std::string sketch_template(const std::string& key);
bool is_known_template(const std::string& key);

// Creates <parent>/<name>/<name>.ino. Refuses an existing target.
FileActionResult create_sketch(const fs::path& parent, const std::string& name,
                               const std::string& template_key);

// If `path` names a sketch folder (a directory containing <name>.ino) or the
// main .ino inside one, returns that folder. Empty otherwise.
fs::path sketch_folder_for(const fs::path& path);

// Copies a flat file or a whole sketch folder under the same parent.
FileActionResult duplicate_path(const fs::path& path, const std::string& new_name);

// Renames a flat file or a sketch folder (including its main .ino).
FileActionResult rename_path(const fs::path& path, const std::string& new_name);

// Removes a file or folder, refusing root and anything outside it.
FileActionResult remove_path(const fs::path& path, const fs::path& root);

// "Practica1" -> "Practica1_copia", then "_copia2", ... until it does not exist.
std::string suggest_copy_name(const fs::path& path);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_FILEACTIONS_HPP
