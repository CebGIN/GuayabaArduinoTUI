#include "tests.hpp"

#include <fstream>

#include "Search.hpp"

namespace {

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path);
    file << text;
}

} // namespace

void run_search_tests() {
    const fs::path root = make_temp_dir("gatu-search");

    write_text(root / "Practica1.cpp",
               "void setup() {\n"
               "    digitalWrite(2, HIGH);\n"
               "}\n");
    write_text(root / "Practica2.cpp",
               "void loop() {\n"
               "    DigitalWrite(3, LOW);\n"
               "}\n");
    write_text(root / "notas.md", "sin coincidencias\n");
    write_text(root / "build" / "generado.cpp", "digitalWrite(4, HIGH);\n");
    write_text(root / ".oculto" / "oculto.cpp", "digitalWrite(5, HIGH);\n");
    write_text(root / "binario.cpp", std::string("digitalWrite\0oculto", 19));

    const std::vector<gatu::SearchHit> hits = gatu::search_text(root, "digitalwrite");
    CHECK(hits.size() == 2);
    CHECK(hits[0].file == root / "Practica1.cpp");
    CHECK(hits[0].line == 2);
    CHECK(hits[0].column == 5);
    CHECK(hits[1].file == root / "Practica2.cpp");
    CHECK(hits[1].line == 2);

    CHECK(gatu::search_text(root, "").empty());
    CHECK(gatu::search_text(root, "no existe").empty());

    gatu::SearchOptions limited;
    limited.max_results = 1;
    CHECK(gatu::search_text(root, "digitalwrite", limited).size() == 1);

    fs::remove_all(root);
}
