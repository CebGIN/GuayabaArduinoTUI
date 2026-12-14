#ifndef GUAYABA_ARDUINO_TUI_SKETCHREPOSITORY_HPP
#define GUAYABA_ARDUINO_TUI_SKETCHREPOSITORY_HPP

#include <filesystem>
#include <string>

namespace gatu {

namespace fs = std::filesystem;

struct PreparedSketch {
    bool ok = false;
    fs::path directory; // folder arduino-cli compiles
    std::string name;   // sketch name (also the .ino stem)
    std::string error;
    std::string log;    // what was copied, for the activity panel
};

/*
    Turns a selected .ino or .cpp into a valid sketch folder under the cache.

    A .cpp cannot be handed to arduino-cli directly: the tool wants a folder with
    a .ino named after it and a setup()/loop(). The app copies the file as
    `<name>.ino` (and any headers next to it) into a fresh cache folder, leaving
    the original untouched. Sibling .cpp/.c files without setup()/loop() are
    copied as helpers.

    A .ino is copied along with its sibling tabs (.ino), headers and helper
    .cpp/.c files. If the .ino is a thin wrapper without setup()/loop(), the
    single sibling .cpp that defines setup()/loop() is copied as the main
    implementation. Selecting a .cpp without setup()/loop() is rejected: it is
    a helper, not a sketch.

    Names are sanitized because arduino-cli rejects some characters in a sketch
    name. The hash of the full source path keeps two same-named files apart.
*/
PreparedSketch prepare_sketch(const fs::path& source, const fs::path& cache_directory);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_SKETCHREPOSITORY_HPP
