#include "tests.hpp"

#include <cstdlib>

#include "EditorLauncher.hpp"

void run_editor_tests() {
    std::string error;
    const std::vector<std::string> simple = gatu::split_command_line("vim -u NONE", &error);
    CHECK(error.empty());
    CHECK(simple.size() == 3);
    CHECK(simple[0] == "vim");
    CHECK(simple[1] == "-u");
    CHECK(simple[2] == "NONE");

    const std::vector<std::string> quoted =
        gatu::split_command_line("code --user-data-dir \"/tmp/con espacio\" --wait", &error);
    CHECK(error.empty());
    CHECK(quoted.size() == 4);
    CHECK(quoted[2] == "/tmp/con espacio");

    CHECK(gatu::split_command_line("", &error).empty());
    CHECK(!error.empty());
    CHECK(gatu::split_command_line("'sin cerrar", &error).empty());
    CHECK(!error.empty());

    const fs::path file = "/tmp/Practica1.cpp";
    const gatu::EditorCommand vim = gatu::build_editor_command("vim", file, 12);
    CHECK(vim.ok());
    CHECK(vim.argv.size() == 3);
    CHECK(vim.argv[0] == "vim");
    CHECK(vim.argv[1] == "+12");
    CHECK(vim.argv[2] == file.string());

    const gatu::EditorCommand nano = gatu::build_editor_command("nano -w", file, 3);
    CHECK(nano.ok());
    CHECK(nano.argv.size() == 4);
    CHECK(nano.argv[1] == "-w");
    CHECK(nano.argv[2] == "+3");

    // Unknown editors do not get the +N argument.
    const gatu::EditorCommand code = gatu::build_editor_command("code --wait", file, 7);
    CHECK(code.ok());
    CHECK(code.argv.size() == 3);
    CHECK(code.argv[1] == "--wait");
    CHECK(code.argv[2] == file.string());

    // No line means no +N even for vim.
    const gatu::EditorCommand no_line = gatu::build_editor_command("vim", file, 0);
    CHECK(no_line.argv.size() == 2);

    // $EDITOR style fallback is resolved, but not asserted to a specific value.
    CHECK(!gatu::resolve_editor("").empty());
}
