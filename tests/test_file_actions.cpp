#include "tests.hpp"

#include <fstream>

#include "FileActions.hpp"

namespace {

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path);
    file << text;
}

std::string read_text(const fs::path& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

} // namespace

void run_file_actions_tests() {
    const fs::path root = make_temp_dir("gatu-actions");
    std::string error;

    CHECK(gatu::is_valid_sketch_name("Blink2", &error));
    CHECK(!gatu::is_valid_sketch_name("con espacio", &error));
    CHECK(!gatu::is_valid_sketch_name("-empieza", &error));
    CHECK(gatu::is_valid_file_name("_nota", &error));

    const gatu::FileActionResult created =
        gatu::create_sketch(root, "Blink2", "blink");
    CHECK(created.ok);
    CHECK(created.path == root / "Blink2" / "Blink2.ino");
    CHECK(read_text(created.path).find("LED_BUILTIN") != std::string::npos);

    // Existing target is refused.
    CHECK(!gatu::create_sketch(root, "Blink2", "empty").ok);

    // The folder and the main .ino are recognized as one sketch.
    CHECK(gatu::sketch_folder_for(root / "Blink2") == root / "Blink2");
    CHECK(gatu::sketch_folder_for(root / "Blink2" / "Blink2.ino") == root / "Blink2");
    CHECK(gatu::sketch_folder_for(root / "Blink2" / "Blink2.ino").filename() == "Blink2");

    // Duplicating a sketch folder renames the inner main .ino too.
    const gatu::FileActionResult copy = gatu::duplicate_path(root / "Blink2", "BlinkCopia");
    CHECK(copy.ok);
    CHECK(copy.path == root / "BlinkCopia" / "BlinkCopia.ino");
    CHECK(fs::exists(root / "BlinkCopia" / "BlinkCopia.ino"));
    CHECK(!fs::exists(root / "BlinkCopia" / "Blink2.ino"));

    // Renaming a sketch folder keeps the invariant.
    const gatu::FileActionResult renamed =
        gatu::rename_path(root / "BlinkCopia", "BlinkRenombrado");
    CHECK(renamed.ok);
    CHECK(renamed.path == root / "BlinkRenombrado" / "BlinkRenombrado.ino");
    CHECK(fs::exists(renamed.path));

    // Flat files keep their extension.
    write_text(root / "Practica1.cpp", "void setup() {}\nvoid loop() {}\n");
    const gatu::FileActionResult flat_copy =
        gatu::duplicate_path(root / "Practica1.cpp", "Practica1_copia");
    CHECK(flat_copy.ok);
    CHECK(flat_copy.path == root / "Practica1_copia.cpp");

    const gatu::FileActionResult flat_rename =
        gatu::rename_path(root / "Practica1_copia.cpp", "Otra");
    CHECK(flat_rename.ok);
    CHECK(fs::exists(root / "Otra.cpp"));

    write_text(root / "Practica1_copia.cpp", "// ocupa el nombre\n");
    CHECK(gatu::suggest_copy_name(root / "Practica1.cpp") == "Practica1_copia2");

    // Deletion refuses the root and paths outside it.
    CHECK(!gatu::remove_path(root, root).ok);
    CHECK(!gatu::remove_path(root.parent_path(), root).ok);
    const gatu::FileActionResult removed =
        gatu::remove_path(root / "BlinkRenombrado", root);
    CHECK(removed.ok);
    CHECK(!fs::exists(root / "BlinkRenombrado"));

    fs::remove_all(root);
}
