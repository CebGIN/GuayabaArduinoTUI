#include "tests.hpp"

#include <fstream>
#include <string>

#include "SketchRepository.hpp"

namespace {

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path);
    file << text;
}

std::string read_text(const fs::path& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

} // namespace

void run_sketch_tests() {
    const fs::path workspace = make_temp_dir("gatu-sketch");
    const fs::path sources = workspace / "Arduino";
    const fs::path cache = workspace / "cache";

    write_text(sources / "Practica1.cpp", "void setup() {}\nvoid loop() {}\n");
    write_text(sources / "Practica2.cpp", "void setup() {}\nvoid loop() {}\n");
    write_text(sources / "helpers.h", "#pragma once\n");

    // A .cpp becomes <name>.ino, only the selected file travels, and headers do.
    const gatu::PreparedSketch cpp = gatu::prepare_sketch(sources / "Practica1.cpp", cache);
    CHECK(cpp.ok);
    CHECK(cpp.name == "Practica1");
    CHECK(cpp.directory.filename() == "Practica1");
    CHECK(fs::exists(cpp.directory / "Practica1.ino"));
    CHECK(read_text(cpp.directory / "Practica1.ino").find("void setup()") != std::string::npos);
    CHECK(fs::exists(cpp.directory / "helpers.h"));
    // The other practice has its own setup()/loop() and must not come along.
    CHECK(!fs::exists(cpp.directory / "Practica2.cpp"));
    CHECK(!fs::exists(cpp.directory / "Practica2.ino"));

    // Two different files with the same stem do not collide.
    const fs::path other = workspace / "otra" / "Practica1.cpp";
    write_text(other, "void setup() {}\nvoid loop() {}\n");
    const gatu::PreparedSketch second = gatu::prepare_sketch(other, cache);
    CHECK(second.ok);
    CHECK(second.directory != cpp.directory);
    CHECK(fs::exists(second.directory / "Practica1.ino"));

    // A .ino keeps its tabs and headers.
    const fs::path sketch = workspace / "Ejemplo";
    write_text(sketch / "Ejemplo.ino", "void setup() {}\nvoid loop() {}\n");
    write_text(sketch / "Extra.ino", "void extra() {}\n");
    write_text(sketch / "config.hpp", "#pragma once\n");

    const gatu::PreparedSketch ino = gatu::prepare_sketch(sketch / "Ejemplo.ino", cache);
    CHECK(ino.ok);
    CHECK(fs::exists(ino.directory / "Ejemplo.ino"));
    CHECK(fs::exists(ino.directory / "Extra.ino"));
    CHECK(fs::exists(ino.directory / "config.hpp"));

    // Re-preparing the same source refreshes the same folder instead of growing.
    const gatu::PreparedSketch again = gatu::prepare_sketch(sources / "Practica1.cpp", cache);
    CHECK(again.ok);
    CHECK(again.directory == cpp.directory);

    // Unsupported extensions are rejected with a message.
    write_text(sources / "notas.txt", "nada\n");
    const gatu::PreparedSketch bad = gatu::prepare_sketch(sources / "notas.txt", cache);
    CHECK(!bad.ok);
    CHECK(!bad.error.empty());

    fs::remove_all(workspace);
}
