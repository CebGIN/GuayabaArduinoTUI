cmake_minimum_required(VERSION 3.14)

project(GuayabaArduinoTUI
    VERSION 0.2.0
    DESCRIPTION "TUI para editar, compilar y cargar sketches en un Arduino conectado"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

# El motor vive como submodulo en third_party/GuayabaTUIEngine (pin v1.4.0-alpha).
# Si el submodulo no esta inicializado, cae a find_package.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/GuayabaTUIEngine/CMakeLists.txt")
    add_subdirectory(third_party/GuayabaTUIEngine)
else()
    find_package(GuayabaTUIEngine 1.4 REQUIRED)
endif()

find_package(Threads REQUIRED)

add_library(guayaba_arduino_core STATIC
    src/Json.cpp
    src/Config.cpp
    src/Selection.cpp
    src/BoardCatalog.cpp
    src/BoardProfiles.cpp
    src/Process.cpp
    src/TreeModel.cpp
    src/SketchRepository.cpp
    src/SerialMonitor.cpp
    src/ArduinoService.cpp
    src/BuildReport.cpp
    src/BuildMetrics.cpp
    src/EditorLauncher.cpp
    src/FileActions.cpp
    src/Search.cpp
)
target_include_directories(guayaba_arduino_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(guayaba_arduino_core PUBLIC Threads::Threads)
target_compile_options(guayaba_arduino_core PRIVATE -Wall -Wextra)

add_executable(guayaba-arduino-tui
    src/main.cpp
    src/App.cpp
    src/EditorRunner.cpp
    src/Ui/AppTabContainer.cpp
    src/Ui/AppTheme.cpp
    src/Ui/BoardPanel.cpp
    src/Ui/MonitorPanel.cpp
    src/Ui/ProblemsPanel.cpp
    src/Ui/SettingsPanel.cpp
    src/Ui/SketchPanel.cpp
    src/Ui/TreeView.cpp
)
target_link_libraries(guayaba-arduino-tui PRIVATE
    guayaba_arduino_core
    GuayabaTUIEngine::GuayabaTUIEngine
)
target_compile_options(guayaba-arduino-tui PRIVATE -Wall -Wextra)

option(GUAYABA_ARDUINO_TUI_TESTS "Compila las pruebas headless de la app" OFF)

if(GUAYABA_ARDUINO_TUI_TESTS)
    enable_testing()
    add_executable(guayaba_arduino_tests
        tests/test_main.cpp
        tests/test_json.cpp
        tests/test_config.cpp
        tests/test_appstate.cpp
        tests/test_selection.cpp
        tests/test_board_catalog.cpp
        tests/test_board_profiles.cpp
        tests/test_tree.cpp
        tests/test_process.cpp
        tests/test_serial.cpp
        tests/test_sketch.cpp
        tests/test_build_report.cpp
        tests/test_build_metrics.cpp
        tests/test_file_actions.cpp
        tests/test_search.cpp
        tests/test_editor.cpp
    )
    target_link_libraries(guayaba_arduino_tests PRIVATE guayaba_arduino_core)
    target_compile_options(guayaba_arduino_tests PRIVATE -Wall -Wextra)
    add_test(NAME guayaba_arduino_tests COMMAND guayaba_arduino_tests)
endif()
