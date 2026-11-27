#include "tests.hpp"

#include <fstream>

#include "TreeModel.hpp"

namespace {

void touch(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path);
    file << "// " << path.filename().string() << "\n";
}

} // namespace

void run_tree_tests() {
    const fs::path root = make_temp_dir("gatu-tree");

    touch(root / "Practicas" / "Practica1.cpp");
    touch(root / "Practicas" / "Practica2.cpp");
    touch(root / "Ejemplos" / "Blink" / "Blink.ino");
    touch(root / "Ejemplos" / "Blink" / "notas.txt");
    touch(root / "suelto.ino");
    touch(root / "build" / "ignorado.cpp");
    touch(root / ".oculto" / "oculto.cpp");

    gatu::TreeModel tree(root, 4, false);

    // Directories first, then files; two levels start expanded; ignored build
    // and hidden directories are gone.
    CHECK(tree.row_count() == 7);
    CHECK(tree.rows()[0].node->name == "Ejemplos");
    CHECK(tree.rows()[0].node->is_dir);
    CHECK(tree.rows()[1].node->name == "Blink");
    CHECK(tree.rows()[1].node->is_dir);
    CHECK(tree.rows()[2].node->name == "Blink.ino");
    CHECK(tree.rows()[3].node->name == "Practicas");
    CHECK(tree.rows()[4].node->name == "Practica1.cpp");
    CHECK(tree.rows()[5].node->name == "Practica2.cpp");
    CHECK(tree.rows()[6].node->name == "suelto.ino");
    CHECK(!tree.rows()[6].node->is_dir);

    // Top-level directories start expanded, so Blink and both practices show.
    const int blink_row = tree.index_of(root / "Ejemplos" / "Blink" / "Blink.ino");
    CHECK(blink_row >= 0);
    CHECK(tree.index_of(root / "build" / "ignorado.cpp") < 0);
    CHECK(tree.index_of(root / ".oculto" / "oculto.cpp") < 0);
    // notas.txt is not a sketch file.
    CHECK(tree.index_of(root / "Ejemplos" / "Blink" / "notas.txt") < 0);

    // The connector prefix grows with depth.
    CHECK(tree.rows()[0].depth == 0);
    CHECK(tree.rows()[blink_row].depth == 2);
    CHECK(tree.rows()[blink_row].prefix.find("   ") != std::string::npos);

    // Collapsing Practicas hides its children.
    tree.set_expanded(root / "Practicas", false);
    CHECK(tree.index_of(root / "Practicas" / "Practica1.cpp") < 0);
    CHECK(tree.index_of(root / "Practicas") >= 0);

    tree.toggle(root / "Practicas");
    CHECK(tree.index_of(root / "Practicas" / "Practica1.cpp") >= 0);

    // expand_to reopens the ancestors of a nested file.
    tree.set_expanded(root / "Ejemplos", false);
    CHECK(tree.index_of(root / "Ejemplos" / "Blink" / "Blink.ino") < 0);
    tree.expand_to(root / "Ejemplos" / "Blink" / "Blink.ino");
    CHECK(tree.index_of(root / "Ejemplos" / "Blink" / "Blink.ino") >= 0);

    // Filter: only matches and their ancestors, directories forced open.
    tree.set_filter("practica2");
    CHECK(tree.row_count() == 2);
    CHECK(tree.rows()[0].node->name == "Practicas");
    CHECK(tree.rows()[1].node->name == "Practica2.cpp");
    CHECK(tree.rows()[0].expanded);

    tree.set_filter("blink");
    CHECK(tree.row_count() == 3);
    CHECK(tree.rows().back().node->name == "Blink.ino");

    tree.set_filter("no-existe");
    CHECK(tree.row_count() == 0);

    tree.set_filter("");
    CHECK(tree.row_count() > 0);

    // A rescan keeps the expansion the user chose.
    tree.set_expanded(root / "Ejemplos", false);
    const int before = tree.row_count();
    tree.rescan();
    CHECK(tree.row_count() == before);
    CHECK(tree.index_of(root / "Ejemplos" / "Blink" / "Blink.ino") < 0);

    fs::remove_all(root);
}
