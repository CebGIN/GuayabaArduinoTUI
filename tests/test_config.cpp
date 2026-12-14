#include "tests.hpp"

#include <fstream>
#include <vector>

#include "Config.hpp"

void run_config_tests() {
    const fs::path directory = make_temp_dir();
    const fs::path ini = directory / "config.ini";

    // Valores por defecto: FQBN automatico y puerto automatico.
    gatu::Config defaults;
    CHECK(defaults.port == "auto");
    CHECK(defaults.fqbn == "auto");
    CHECK(gatu::help_text().find("--fqbn FQBN") != std::string::npos);
    CHECK(gatu::help_text().find("por defecto: auto") != std::string::npos);

    {
        std::ofstream file(ini);
        file << "# comentario\n"
             << "[general]\n"
             << "root = /tmp/sketches\n"
             << "port = /dev/ttyUSB1\n"
             << "baud = 57600\n"
             << "fqbn = arduino:avr:uno\n"
             << "arduino_cli = \"/opt/arduino cli/arduino-cli\"\n"
             << "max_depth = 7\n"
             << "show_hidden = yes\n"
             << "editor = nano -w\n"
             << "bell = off\n"
             << "desconocida = 1\n";
    }

    std::vector<std::string> warnings;
    gatu::Config config;
    config = gatu::load_config(ini.string(), config, &warnings);

    CHECK(config.root == "/tmp/sketches");
    CHECK(config.port == "/dev/ttyUSB1");
    CHECK(config.baud == 57600);
    CHECK(config.fqbn == "arduino:avr:uno");
    CHECK(config.arduino_cli == "/opt/arduino cli/arduino-cli");
    CHECK(config.max_depth == 7);
    CHECK(config.show_hidden);
    CHECK(config.editor == "nano -w");
    CHECK(config.bell == "off");
    CHECK(warnings.size() == 1);

    // Missing file leaves everything untouched.
    gatu::Config untouched;
    untouched.root = "kept";
    untouched = gatu::load_config((directory / "absent.ini").string(), untouched, nullptr);
    CHECK(untouched.root == "kept");

    // Command line overrides the file.
    std::vector<std::string> arguments = {
        "guayaba-arduino-tui",
        "--config", ini.string(),
        "--root", ".",
        "--port=/dev/ttyACM0",
        "--baud", "115200",
        "--max-depth", "2",
        "--editor", "vim",
        "--bell", "errors",
    };
    std::vector<char*> raw;
    for (std::string& argument : arguments) raw.push_back(argument.data());

    gatu::Config parsed;
    int exit_code = 0;
    CHECK(gatu::parse_arguments(static_cast<int>(raw.size()), raw.data(), parsed, exit_code));
    CHECK(exit_code == 0);
    CHECK(parsed.root == ".");
    CHECK(parsed.port == "/dev/ttyACM0");
    CHECK(parsed.baud == 115200);
    CHECK(parsed.max_depth == 2);
    // Not overridden, so it still comes from the INI.
    CHECK(parsed.fqbn == "arduino:avr:uno");
    CHECK(parsed.editor == "vim");
    CHECK(parsed.bell == "errors");
    CHECK(parsed.config_path == ini.string());

    // Saving rewrites every known key and loads back to the same values.
    const fs::path saved = directory / "guardada" / "config.ini";
    std::string save_error;
    parsed.root = "/tmp/otra raiz";
    CHECK(gatu::save_config(saved.string(), parsed, &save_error));
    CHECK(save_error.empty());
    CHECK(fs::exists(saved));

    gatu::Config reloaded;
    reloaded = gatu::load_config(saved.string(), reloaded, nullptr);
    CHECK(reloaded.root == "/tmp/otra raiz");
    CHECK(reloaded.port == "/dev/ttyACM0");
    CHECK(reloaded.baud == 115200);
    CHECK(reloaded.fqbn == "arduino:avr:uno");
    CHECK(reloaded.editor == "vim");
    CHECK(reloaded.bell == "errors");
    CHECK(reloaded.max_depth == 2);

    // Invalid values are rejected.
    std::vector<std::string> bad = {"guayaba-arduino-tui", "--baud", "nope"};
    std::vector<char*> bad_raw;
    for (std::string& argument : bad) bad_raw.push_back(argument.data());
    gatu::Config bad_config;
    exit_code = 0;
    CHECK(!gatu::parse_arguments(static_cast<int>(bad_raw.size()), bad_raw.data(),
                                 bad_config, exit_code));
    CHECK(exit_code == 2);

    fs::remove_all(directory);
}
