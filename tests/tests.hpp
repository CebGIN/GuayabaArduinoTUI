#ifndef GUAYABA_ARDUINO_TUI_TESTS_HPP
#define GUAYABA_ARDUINO_TUI_TESTS_HPP

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if (!(condition)) {                                                               \
            std::cerr << "FALLO " << __FILE__ << ":" << __LINE__ << ": " #condition "\n";  \
            std::exit(1);                                                                 \
        }                                                                                 \
    } while (false)

inline fs::path make_temp_dir() {
    const char* env = std::getenv("TMPDIR");
    fs::path base = (env != nullptr && *env != '\0') ? fs::path(env)
                                                     : fs::temp_directory_path();
    std::string buffer = (base / "guayaba-test-XXXXXX").string();
    char* created = mkdtemp(buffer.data());
    if (created == nullptr) {
        std::cerr << "no se pudo crear el directorio temporal\n";
        std::exit(1);
    }
    return fs::path(created);
}

void run_json_tests();
void run_config_tests();
void run_appstate_tests();
void run_selection_tests();
void run_board_catalog_tests();
void run_board_profiles_tests();
void run_tree_tests();
void run_process_tests();
void run_serial_tests();
void run_sketch_tests();
void run_build_report_tests();
void run_build_metrics_tests();
void run_file_actions_tests();
void run_search_tests();
void run_editor_tests();

#endif // GUAYABA_ARDUINO_TUI_TESTS_HPP
