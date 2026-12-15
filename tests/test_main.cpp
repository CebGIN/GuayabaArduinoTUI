#include "tests.hpp"

int main() {
    run_json_tests();
    run_config_tests();
    run_appstate_tests();
    run_selection_tests();
    run_board_catalog_tests();
    run_board_profiles_tests();
    run_tree_tests();
    run_process_tests();
    run_serial_tests();
    run_sketch_tests();
    run_build_report_tests();
    run_build_metrics_tests();
    run_file_actions_tests();
    run_search_tests();
    run_editor_tests();

    std::cout << "all checks passed.\n";
    return 0;
}
