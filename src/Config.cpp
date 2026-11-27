#include "Config.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

namespace gatu {

namespace {

std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string home_dir() {
    const char* home = std::getenv("HOME");
    return home == nullptr ? std::string() : std::string(home);
}

std::string xdg_dir(const char* variable, const std::string& fallback_suffix) {
    const char* value = std::getenv(variable);
    if (value != nullptr && value[0] != '\0') return std::string(value);

    const std::string home = home_dir();
    if (home.empty()) return "." + fallback_suffix;
    return home + fallback_suffix;
}

bool parse_int(const std::string& text, int& out) {
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(text, &consumed);
        if (consumed != text.size()) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_bool(const std::string& text, bool& out) {
    if (text == "1" || text == "true" || text == "yes" || text == "on") {
        out = true;
        return true;
    }
    if (text == "0" || text == "false" || text == "no" || text == "off") {
        out = false;
        return true;
    }
    return false;
}

void apply_key(Config& config, std::string key, const std::string& value,
               std::vector<std::string>* warnings) {
    if (key == "root") {
        config.root = value;
    } else if (key == "port") {
        config.port = value;
    } else if (key == "fqbn") {
        config.fqbn = value;
    } else if (key == "arduino_cli") {
        config.arduino_cli = value;
    } else if (key == "baud") {
        if (!parse_int(value, config.baud) || config.baud <= 0) {
            if (warnings != nullptr) warnings->push_back("baud no valido: " + value);
        }
    } else if (key == "max_depth") {
        if (!parse_int(value, config.max_depth) || config.max_depth < 0) {
            if (warnings != nullptr) warnings->push_back("max_depth no valido: " + value);
        }
    } else if (key == "show_hidden") {
        if (!parse_bool(value, config.show_hidden) && warnings != nullptr) {
            warnings->push_back("show_hidden no valido: " + value);
        }
    } else if (warnings != nullptr) {
        warnings->push_back("clave desconocida en config: " + key);
    }
}

} // namespace

std::string default_config_path() {
    return xdg_dir("XDG_CONFIG_HOME", "/.config") + "/guayaba-arduino-tui/config.ini";
}

std::string default_cache_dir() {
    return xdg_dir("XDG_CACHE_HOME", "/.cache") + "/guayaba-arduino-tui";
}

Config load_config(const std::string& path, Config config, std::vector<std::string>* warnings) {
    std::ifstream file(path);
    if (!file.is_open()) return config;

    std::string line;
    int line_number = 0;
    while (std::getline(file, line)) {
        ++line_number;
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#' || cleaned[0] == ';') continue;
        if (cleaned[0] == '[') continue;

        const std::size_t equals = cleaned.find('=');
        if (equals == std::string::npos) {
            if (warnings != nullptr) {
                warnings->push_back("config linea " + std::to_string(line_number) + ": falta '='");
            }
            continue;
        }

        std::string key = trim(cleaned.substr(0, equals));
        std::string value = trim(cleaned.substr(equals + 1));

        // Strip one pair of surrounding quotes, so paths with spaces are easy.
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }

        apply_key(config, std::move(key), value, warnings);
    }

    return config;
}

bool parse_arguments(int argc, char** argv, Config& config, int& exit_code) {
    exit_code = 0;

    // First pass: find --config so the file is loaded before the rest.
    std::string config_path = default_config_path();
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--config" && i + 1 < argc) {
            config_path = argv[i + 1];
        } else if (argument.rfind("--config=", 0) == 0) {
            config_path = argument.substr(9);
        }
    }

    config = load_config(config_path, config, &config.warnings);

    for (int i = 1; i < argc; ++i) {
        std::string argument = argv[i];

        auto value = [&](const std::string& flag, std::string& target) -> bool {
            if (argument == flag) {
                if (i + 1 >= argc) {
                    std::cerr << "Falta el valor de " << flag << "\n";
                    exit_code = 2;
                    return false;
                }
                target = argv[++i];
                return true;
            }
            const std::string prefix = flag + "=";
            if (argument.rfind(prefix, 0) == 0) {
                target = argument.substr(prefix.size());
                return true;
            }
            return false;
        };

        std::string value_text;
        if (argument == "-h" || argument == "--help") {
            std::cout << help_text();
            return false;
        }
        if (argument == "--version") {
            std::cout << "guayaba-arduino-tui 0.1.0\n";
            return false;
        }
        if (argument == "--config" || argument.rfind("--config=", 0) == 0) {
            if (argument == "--config") ++i;
            continue;
        }
        if (value("--root", config.root)) {
            continue;
        }
        if (exit_code != 0) return false;
        if (value("--port", config.port)) {
            continue;
        }
        if (exit_code != 0) return false;
        if (value("--fqbn", config.fqbn)) {
            continue;
        }
        if (exit_code != 0) return false;
        if (value("--arduino-cli", config.arduino_cli)) {
            continue;
        }
        if (exit_code != 0) return false;
        if (value("--baud", value_text)) {
            if (!parse_int(value_text, config.baud) || config.baud <= 0) {
                std::cerr << "baud no valido: " << value_text << "\n";
                exit_code = 2;
                return false;
            }
            continue;
        }
        if (exit_code != 0) return false;
        if (value("--max-depth", value_text)) {
            if (!parse_int(value_text, config.max_depth) || config.max_depth < 0) {
                std::cerr << "max-depth no valido: " << value_text << "\n";
                exit_code = 2;
                return false;
            }
            continue;
        }
        if (argument == "--show-hidden") {
            config.show_hidden = true;
            continue;
        }

        std::cerr << "Argumento desconocido: " << argument << "\n\n" << help_text();
        exit_code = 2;
        return false;
    }

    return true;
}

std::string help_text() {
    std::ostringstream out;
    out
        << "guayaba-arduino-tui - compila y carga sketches en un Arduino conectado\n"
        << "\n"
        << "Uso: guayaba-arduino-tui [opciones]\n"
        << "\n"
        << "Opciones:\n"
        << "  --root DIR            directorio raiz del arbol (por defecto: el actual)\n"
        << "  --port DEV            puerto serie, o 'auto' (por defecto: auto)\n"
        << "  --fqbn FQBN           placa/objetivo de arduino-cli\n"
        << "                        (por defecto: arduino:avr:nano:cpu=atmega328old)\n"
        << "  --baud N              baudios del monitor serie (por defecto: 9600)\n"
        << "  --arduino-cli RUTA    binario de arduino-cli (por defecto: arduino-cli)\n"
        << "  --max-depth N         profundidad del arbol (por defecto: 4)\n"
        << "  --show-hidden         incluye archivos y carpetas ocultos\n"
        << "  --config ARCHIVO      archivo INI de configuracion\n"
        << "  -h, --help            esta ayuda\n"
        << "  --version             version\n"
        << "\n"
        << "Config por defecto: " << default_config_path() << "\n"
        << "Teclas: c compilar, u subir, m monitor, r refrescar, q salir\n";
    return out.str();
}

} // namespace gatu
