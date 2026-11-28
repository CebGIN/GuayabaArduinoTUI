#include "tests.hpp"

#include "BuildReport.hpp"

void run_build_report_tests() {
    const fs::path cache = "/home/user/.cache/guayaba-arduino-tui/sketches/Practica1-abc/Practica1";
    const fs::path source = "/home/user/Arduino/Practica1.cpp";

    const std::string spanish =
        "El Sketch usa 924 bytes (3%) del espacio de almacenamiento de programa. "
        "El máximo es 30720 bytes.\n"
        "Las variables Globales usan 9 bytes (0%) de la memoria dinámica, dejando "
        "2039 bytes para las variables locales. El máximo es 2048 bytes.\n"
        "/home/user/.cache/guayaba-arduino-tui/sketches/Practica1-abc/Practica1/Practica1.ino:2:11: "
        "error: expected primary-expression before ';' token\n"
        "/home/user/.cache/guayaba-arduino-tui/sketches/Practica1-abc/Practica1/helpers.h:7:3: "
        "warning: unused variable 'x'\n"
        "/home/user/Arduino/libraries/Servo/Servo.cpp:10:1: error: something broke\n"
        "collect2: error: ld returned 1 exit status\n";

    const gatu::BuildReport report = gatu::parse_build_output(spanish, cache, source);
    CHECK(report.memory.known);
    CHECK(report.memory.flash_used == 924);
    CHECK(report.memory.flash_max == 30720);
    CHECK(report.memory.ram_used == 9);
    CHECK(report.memory.ram_max == 2048);

    CHECK(report.diagnostics.size() == 3);
    CHECK(report.error_count() == 2);
    CHECK(report.warning_count() == 1);

    CHECK(report.diagnostics[0].file == source);
    CHECK(report.diagnostics[0].line == 2);
    CHECK(report.diagnostics[0].column == 11);
    CHECK(report.diagnostics[0].severity == gatu::DiagnosticSeverity::Error);
    CHECK(report.diagnostics[0].mapped);

    CHECK(report.diagnostics[1].file == "/home/user/Arduino/helpers.h");
    CHECK(report.diagnostics[1].severity == gatu::DiagnosticSeverity::Warning);
    CHECK(report.diagnostics[1].mapped);

    CHECK(report.diagnostics[2].file == "/home/user/Arduino/libraries/Servo/Servo.cpp");
    CHECK(!report.diagnostics[2].mapped);

    const std::string english =
        "Sketch uses 1024 bytes (3%) of program storage space. Maximum is 32256 bytes.\n"
        "Global variables use 20 bytes (0%) of dynamic memory, leaving 2028 bytes for "
        "local variables. Maximum is 2048 bytes.\n";
    const gatu::BuildReport english_report = gatu::parse_build_output(english);
    CHECK(english_report.memory.flash_used == 1024);
    CHECK(english_report.memory.flash_max == 32256);
    CHECK(english_report.memory.ram_used == 20);
    CHECK(english_report.diagnostics.empty());

    // ANSI sequences and duplicate diagnostics.
    const std::string dirty =
        "\x1b[91m/tmp/x.ino:1:2: error: boom\x1b[0m\n"
        "/tmp/x.ino:1:2: error: boom\n";
    const gatu::BuildReport dirty_report = gatu::parse_build_output(dirty);
    CHECK(dirty_report.diagnostics.size() == 1);
    CHECK(dirty_report.diagnostics[0].file == "/tmp/x.ino");

    // A non-sketch file name must not be remapped.
    const gatu::BuildReport unrelated = gatu::parse_build_output(
        "/tmp/other.cpp:3:1: error: nope\n", cache, source);
    CHECK(unrelated.diagnostics.size() == 1);
    CHECK(unrelated.diagnostics[0].file == "/tmp/other.cpp");
    CHECK(!unrelated.diagnostics[0].mapped);
}
