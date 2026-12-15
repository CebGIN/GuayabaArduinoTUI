#ifndef GUAYABA_ARDUINO_TUI_CONFIG_HPP
#define GUAYABA_ARDUINO_TUI_CONFIG_HPP

#include <string>
#include <vector>

namespace gatu {

/*
    Runtime configuration. Values come from the INI file first, then command-line
    flags override them. `root` empty means "the directory the app was started
    in", which is the default the user asked for.
*/
struct Config {
    std::string root;
    std::string port = "auto";
    std::string fqbn = "auto";
    int baud = 9600;
    std::string arduino_cli = "arduino-cli";
    int max_depth = 4;
    bool show_hidden = false;

    // Empty means $VISUAL/$EDITOR/nano, resolved at launch time.
    std::string editor;

    // "errors" rings the bell when a job fails; "off" never does.
    std::string bell = "errors";

    // Where load/save read and write. Filled by parse_arguments().
    std::string config_path;

    // Filled by load_config()/parse_arguments(): warnings the UI can show.
    std::vector<std::string> warnings;
};

std::string default_config_path();
std::string default_profiles_path();
std::string default_cache_dir();

// Missing file is not an error: it returns `config` unchanged.
Config load_config(const std::string& path, Config config, std::vector<std::string>* warnings);

// Writes every known key to `path`, atomically (a sibling .tmp then rename).
// Missing parent directories are created.
bool save_config(const std::string& path, const Config& config, std::string* error);

// Parses the flags the app understands. Returns false when --help/--version was
// printed or an argument is invalid; `exit_code` then carries what main() should
// return.
bool parse_arguments(int argc, char** argv, Config& config, int& exit_code);

std::string help_text();

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_CONFIG_HPP
