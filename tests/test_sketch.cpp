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
    write_text(sources / "helper.cpp", "void helper() {}\n");
    write_text(sources / "helpers.h", "#pragma once\n");

    // A .cpp becomes <name>.ino. The selected file and the helper .cpp travel;
    // the other practice has its own setup()/loop() and must not come along.
    const gatu::PreparedSketch cpp = gatu::prepare_sketch(sources / "Practica1.cpp", cache);
    CHECK(cpp.ok);
    CHECK(cpp.name == "Practica1");
    CHECK(cpp.directory.filename() == "Practica1");
    CHECK(fs::exists(cpp.directory / "Practica1.ino"));
    CHECK(read_text(cpp.directory / "Practica1.ino").find("void setup()") != std::string::npos);
    CHECK(fs::exists(cpp.directory / "helpers.h"));
    CHECK(fs::exists(cpp.directory / "helper.cpp"));
    CHECK(!fs::exists(cpp.directory / "Practica2.cpp"));
    CHECK(!fs::exists(cpp.directory / "Practica2.ino"));

    // A .cpp helper without setup()/loop() cannot be a sketch by itself.
    const gatu::PreparedSketch helper = gatu::prepare_sketch(sources / "helper.cpp", cache);
    CHECK(!helper.ok);
    CHECK(!helper.error.empty());

    // Two different files with the same stem do not collide.
    const fs::path other = workspace / "otra" / "Practica1.cpp";
    write_text(other, "void setup() {}\nvoid loop() {}\n");
    const gatu::PreparedSketch second = gatu::prepare_sketch(other, cache);
    CHECK(second.ok);
    CHECK(second.directory != cpp.directory);
    CHECK(fs::exists(second.directory / "Practica1.ino"));

    // A .ino keeps its tabs and headers, plus helper .cpp files. A sibling
    // .cpp with its own setup()/loop() is an independent sketch: do not copy it.
    const fs::path sketch = workspace / "Ejemplo";
    write_text(sketch / "Ejemplo.ino", "void setup() {}\nvoid loop() {}\n");
    write_text(sketch / "Extra.ino", "void extra() {}\n");
    write_text(sketch / "config.hpp", "#pragma once\n");
    write_text(sketch / "helper.cpp", "void helper() {}\n");
    write_text(sketch / "Otro.cpp", "void setup() {}\nvoid loop() {}\n");

    const gatu::PreparedSketch ino = gatu::prepare_sketch(sketch / "Ejemplo.ino", cache);
    CHECK(ino.ok);
    CHECK(fs::exists(ino.directory / "Ejemplo.ino"));
    CHECK(fs::exists(ino.directory / "Extra.ino"));
    CHECK(fs::exists(ino.directory / "config.hpp"));
    CHECK(fs::exists(ino.directory / "helper.cpp"));
    CHECK(!fs::exists(ino.directory / "Otro.cpp"));

    // The project pattern: thin .ino wrapper + main.cpp + helper .cpp + headers.
    const fs::path wrapper = workspace / "Wrapper";
    write_text(wrapper / "Wrapper.ino", "// el codigo esta en main.cpp\n");
    write_text(wrapper / "main.cpp", "void setup() {}\nvoid loop() {}\n");
    write_text(wrapper / "helper.cpp", "void helper() {}\n");
    write_text(wrapper / "config.hpp", "#pragma once\n");

    const gatu::PreparedSketch wrapped = gatu::prepare_sketch(wrapper / "Wrapper.ino", cache);
    CHECK(wrapped.ok);
    CHECK(fs::exists(wrapped.directory / "Wrapper.ino"));
    CHECK(fs::exists(wrapped.directory / "main.cpp"));
    CHECK(fs::exists(wrapped.directory / "helper.cpp"));
    CHECK(fs::exists(wrapped.directory / "config.hpp"));

    // Selecting main.cpp directly also works and brings the helper.
    const gatu::PreparedSketch main_cpp = gatu::prepare_sketch(wrapper / "main.cpp", cache);
    CHECK(main_cpp.ok);
    CHECK(fs::exists(main_cpp.directory / "main.ino"));
    CHECK(fs::exists(main_cpp.directory / "helper.cpp"));
    CHECK(!fs::exists(main_cpp.directory / "Wrapper.ino"));

    // A wrapper .ino with no .cpp main is an error, not a broken build.
    const fs::path empty = workspace / "Vacio";
    write_text(empty / "Vacio.ino", "// sin setup/loop\n");
    const gatu::PreparedSketch no_main = gatu::prepare_sketch(empty / "Vacio.ino", cache);
    CHECK(!no_main.ok);
    CHECK(!no_main.error.empty());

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
