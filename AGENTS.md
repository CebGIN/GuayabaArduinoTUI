# AGENTS.md

C++17 terminal UI for editing/compiling/uploading Arduino sketches. Namespace `gatu`.
Linux-only in practice: `SerialMonitor`/`Process` use termios, `fork`, `setsid`.
`README.md` is the user-facing reference (flags, keys, config, cache layout).

## Commands

```bash
# App
cmake -S . -B build
cmake --build build -j
./build/guayaba-arduino-tui --root examples   # root defaults to CWD

# Headless tests (separate build dir; build-* is gitignored)
cmake -S . -B build-tests -DGUAYABA_ARDUINO_TUI_TESTS=ON
cmake --build build-tests -j
./build-tests/guayaba_arduino_tests
ctest --test-dir build-tests --output-on-failure
```

No CI, linter, formatter, or clang-tidy config exists. Build + tests are the gate.

- Tests are one binary with no filter; `CHECK` prints the file/line and calls
  `std::exit(1)`, so later suites never run. To isolate, comment out calls in
  `tests/test_main.cpp`.
- A new test file must be registered in three places: `CMakeLists.txt` (tests
  target), `tests/tests.hpp` (`run_*_tests()` declaration), and `test_main.cpp`.
- Tests are headless: no Arduino, `arduino-cli`, or display needed. `test_serial`
  uses `openpty()`; other suites use `make_temp_dir()` under `$TMPDIR` (or the
  system temp dir when unset). No manual temp dir setup is needed.
- `third_party/GuayabaTUIEngine` has its own opt-in tests:
  `cmake -S . -B build-engine -DGUAYABA_BUILD_TESTS=ON` (one executable per
  suite, unlike the app tests).

## Architecture

- `guayaba_arduino_core` (all `src/*.cpp` except `main`, `App`, `EditorRunner`,
  `Ui/*`) is headless and is the only library tests link. Put testable logic
  here; `App.cpp` is the untested UI layer.
- UI is a single ~2200-line `App.cpp`: `build_scene()` wires widgets and
  `AppController` (a `Script<Node>`) holds state. Global shortcuts live in
  `AppController::on_unhandled_input`; text fields consume keys first, and open
  overlays get priority, so shortcuts are not global in practice.
- `ArduinoService` owns a job worker plus a port scanner polling every 2 s.
  `arduino-cli` is never called from the UI thread. Worker progress reaches the
  UI only as `SharedState` snapshots (`std::mutex`, generation counter), read
  every 100 ms in `on_process`; the loop is capped at 30 fps.
- Every compile/upload is preceded by `prepare_sketch()`: the selected `.ino`
  or `.cpp` (plus sibling tabs, headers and helper `.cpp`/`.c` files) is copied
  to `~/.cache/guayaba-arduino-tui/sketches/...`. A `.cpp` becomes `<name>.ino`
  there. A thin `.ino` wrapper without `setup()`/`loop()` pulls the single
  sibling `.cpp` that defines them; a `.cpp` helper without `setup()`/`loop()`
  is rejected. `BuildReport` maps cache paths back to the user's files; never
  point `arduino-cli` at the source folder instead.
- Upload always compiles first in the same job (`run_job`).
- `BoardCatalog` owns the FQBN picker catalog: AVR presets plus
  `arduino-cli board listall --format json` loaded in a worker thread. It caches
  a trimmed JSON atomically at `<cache_dir>/boards.json` for 24 h; a fresh cache
  skips the command, and a stale one is served while refreshing.
- Config precedence is INI (`~/.config/guayaba-arduino-tui/config.ini`) then CLI
  flags. `F2` rewrites the INI atomically but not `root`/`arduino_cli`.
- Default FQBN is `arduino:avr:nano:cpu=atmega328old` (old Nano bootloader);
  this is intentional, not a typo.
- External editor run suspends/resumes the terminal
  (`SceneManager::suspend_terminal()`); graphical editors need `--wait`.

## Third-party engine

- `third_party/GuayabaTUIEngine` is a **Git submodule** pinned to
  `v1.4.0-alpha`. Run `git submodule update --init --recursive` after clone or
  branch switch. Do not edit files inside the submodule from the app repo:
  prefer fixing app code, and pin a new upstream tag if the engine must change.
  Its `README.md` is the authoritative API guide for scene/node/script, input
  routing, containers, signals, `TabContainer`, and overlays.
- App code includes `<guayaba/Guayaba.hpp>` and uses `guayaba::` types. For
  custom `Node`/`Control` subclasses, visibility wrappers mean the overridable
  hooks are `on_update`, `on_draw`, `on_update_layout`, `on_route_input`,
  `on_route_unhandled_input`; scripts such as `AppController` use
  `on_process`/`on_input`/`on_unhandled_input`.

## Conventions

- User-facing strings, log messages, docs, and commit messages are Spanish;
  identifiers and comments are mixed Spanish/English.
- Nothing is generated; `build/`, `build-*/`, and `compile_commands.json` are
  ignored artifacts and should not be committed.
