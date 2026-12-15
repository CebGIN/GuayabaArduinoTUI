# AGENTS.md

C++17 terminal UI for editing/compiling/uploading Arduino sketches. Namespace `gatu`.
Linux-only in practice: `SerialMonitor`/`Process` use termios, `fork`, `setsid`.
`README.md` is the user-facing reference (flags, keys, tabs, theme, config, cache layout).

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
Owned targets (`guayaba_arduino_core`, `guayaba-arduino-tui`, tests) build with
`-Wall -Wextra`; keep them warning-free.

- Tests are one binary with no filter; `CHECK` prints the file/line and calls
  `std::exit(1)`, so later suites never run. To isolate, comment out calls in
  `tests/test_main.cpp`.
- A new test file must be registered in three places: `CMakeLists.txt` (tests
  target), `tests/tests.hpp` (`run_*_tests()` declaration), and
  `tests/test_main.cpp`.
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
- `App.cpp`: `build_scene()` attaches `AppController` (a `Script<Node>`).
  `on_attached()` calls `build_ui()`, which builds the whole scene tree and
  keeps `NodeRef`s directly (no path lookups); `on_enter_tree()` opens the
  startup port picker when needed. Global shortcuts live in
  `AppController::on_unhandled_input`; text fields consume keys first, and modal
  overlays block scene input entirely.
- UI layout is built with engine controls: root background -> `VBox` shell with
  global header labels, `AppTabContainer` (`TabContainer` subclass with themed
  bar: `1 Sketch`, `2 Placa`, `3 Monitor`, `4 Problemas`), global footer action
  buttons and status bar. Each tab page is a `PanelContainer` built by its panel
  class in `src/Ui/`:
  - `SketchPanel.*`: filter + `TreeView`, activity log scroll, selected sketch
    status and last job output.
  - `BoardPanel.*`: active port/board/FQBN info, port-picker button, settings
    button, `Guardar placa (F4)` button, saved-board profile list (`MIS PLACAS`)
    with connection state per profile + rename/delete buttons, and FQBN catalog
    search/list/actions in a nested split.
  - `MonitorPanel.*`: `SerialMonitor`, transcript view, open/close, baud picker
    trigger, timestamps, pause, clear, send field + line-ending selector.
  - `ProblemsPanel.*`: diagnostics list, FLASH/RAM bars with deltas, job status
    and duration, empty/compile messages.
  - `SettingsPanel.*`: builds the F2 overlay (all config fields) and manages its
    option lists/cycles; applies through a callback in `AppController`.
  - `AppTheme.*`: fixed "terminal moderno" `guayaba::Theme` + ANSI palette and
    role style helpers. `apply_terminal_theme()` calls `guayaba::apply_theme()`
    explicitly on the scene and on every overlay (the engine does not apply
    themes automatically). No runtime theme switching.
  - `UiCommon.hpp`: pure helpers (truncation, tail lines, stretched labels,
    rows, buttons, line edits, lists, scrolls), `ModalBackdrop`/`make_dialog`
    (full-screen opaque backdrop + centered proportional dialog), and
    `OverlayKeyScript`.
- **Overlay contract**: every dialog is a root created with
  `SceneManager::push_overlay(unique_ptr<Node>, OverlayOptions)` and tracked by
  `NodeRef<Node>` in `AppController::overlay_stack`. Close via `pop_overlay()`
  (`close_top_overlay()`) or engine `close_on_escape`; cleanup is reconciled in
  `sync_overlay_stack()` when an overlay dies. Never destroy overlay nodes by
  hand. Focus restore is the engine's. Overlay roots carry an `OverlayKeyScript`
  because modal overlays clear scene unhandled input and `FocusManager` only
  walks the scene root, so Tab must cycle `FocusManager::get_focusable(overlay)`
  and each overlay handles its own keys (`r` in picker, `y`/`n` in confirm,
  left/right in settings, any key in help, etc.).
- **Selection/focus flow**: `Selection.hpp` owns `SessionSelection{port,fqbn}`,
  `choose_port()` (explicit config port > valid session port > needs_picker) and
  `resolve_fqbn()` (explicit config fqbn > explicit session choice/profile >
  detected board > needs_selection). Session selections are never written to
  config.ini. `AppController::begin_action()` orchestrates pending actions
  across overlays: upload/monitor ensure port first (open port picker if
  needed), then resolve FQBN (open FQBN picker if needed), call
  `service.set_fqbn(resolved)` before any job, and resume the same action after
  the overlay closes. `--port` explicit skips the startup picker. The runtime
  `ArduinoService` port/fqbn are kept synced with config/session so monitor and
  scanner point at the active port.
- **Board profiles**: `BoardProfiles.*` (headless core) persists
  `alias + fqbn + board_name + vid/pid/serial/by_path` in
  `<config_dir>/perfiles.ini` (atomic `.tmp` + rename; config dir via
  `default_profiles_path()` in `Config`). It validates aliases/FQBNs, parses
  corrupt files with warnings, and exposes
  `resolve_profile_port(profile, detected_ports)`: serial+VID/PID first, then
  VID/PID (excluding ports with a different serial), tie-break by `by_path`
  from `/dev/serial/by-path`, `Ambiguous` with candidates or `NotFound`.
  `ArduinoService` fills `DetectedPort::by_path` on every scan. `AppController`
  tracks `active_profile_alias`; applying a profile sets session FQBN/port and
  refreshes UIs; before upload/monitor actions it re-resolves the profile port
  (opening a filtered port picker on ambiguity). Manual port/FQBN changes clear
  the active alias; renaming the active profile updates it. Profile operations:
  `F4` save current board (if FQBN is unresolved it opens the FQBN picker with
  `PendingAction::SaveProfile` and then continues to the alias overlay; requires
  active port + resolved FQBN, confirm on overwrite), `F6` rename, `Delete`
  remove (F6/Delete only in Placa tab), all via modal text/confirm overlays. Saved profiles also appear first in the FQBN
  picker and as `[perfil: alias]` hints in the port picker. Explicit config/CLI
  port or fqbn still wins and is logged.
- `ArduinoService` owns a job worker plus a port scanner polling every 2 s.
  `arduino-cli` is never called from the UI thread. Worker progress reaches the
  UI only as `SharedState` snapshots (`std::mutex`, generation counter), read
  every 100 ms in `on_process`; the loop is capped at 30 fps. A finished job is
  processed whenever its generation changes (even for a very fast job that
  never exposes a Running snapshot); `SharedState::start_job()` keeps the
  generation monotonic across jobs (bug fix in core so fast consecutive jobs
  are not missed).
- `BoardCatalog` owns the FQBN picker catalog: AVR presets plus
  `arduino-cli board listall --format json` loaded in a worker thread. It caches
  a trimmed JSON atomically at `<cache_dir>/boards.json` for 24 h; a fresh cache
  skips the command, and a stale one is served while refreshing. `AppController`
  owns it and polls `loading()/error()/using_cache()/last_updated()` every
  100 ms, updating Placa and an open FQBN picker without blocking a frame. The
  constructor already loads cache / launches refresh when missing or stale, so
  the app does not force an unconditional refresh that would bypass the TTL.
- `BuildMetricsTracker` lives in `AppController`: on every finished job it
  records `job.log` using the sketch path as key and the duration measured from
  job start (`job_started_at`) to finish, and passes the resulting
  `BuildMetrics` to `ProblemsPanel`.
- `SerialMonitor` is owned by `MonitorPanel`; `AppController` drains it every
  100 ms regardless of active tab. Monitor port comes from the
  config/session port provider (never a stale auto port). Baud changes restart
  an open monitor; `MonitorPanel::finish_job()` reopens the monitor after upload
  or `s` and reports whether it reopened so the UI can show the Monitor tab.
- Every compile/upload is preceded by `prepare_sketch()`: the selected `.ino`
  or `.cpp` (plus sibling tabs, headers and helper `.cpp`/`.c` files) is copied
  to `~/.cache/guayaba-arduino-tui/sketches/...`. A `.cpp` becomes `<name>.ino`
  there. A thin `.ino` wrapper without `setup()`/`loop()` pulls the single
  sibling `.cpp` that defines them; a `.cpp` helper without `setup()`/`loop()`
  is rejected. `BuildReport` maps cache paths back to the user's files; never
  point `arduino-cli` at the source folder instead.
- Upload always compiles first in the same job (`run_job`).
- Config precedence is INI (`~/.config/guayaba-arduino-tui/config.ini`) then CLI
  flags. `F2` settings overlay rewrites the INI atomically (sibling `.tmp` then
  rename) for port, fqbn, baud, editor, bell, max_depth, show_hidden but not
  `root`/`arduino_cli`. Applying settings updates the tree model (recreated for
  depth/hidden changes), monitor baud, service port/fqbn and rescans; changing
  config port/fqbn clears `active_profile_alias`. Saved board profiles live in a
  separate `<config_dir>/perfiles.ini`, never in `config.ini`.
- Default FQBN is `auto` (resolved from detected board, or explicit session
  profile/catalog/picker choice, or FQBN picker at compile); default port is
  `auto` (always opens the port picker at startup unless `--port`/config
  explicit). AVR Nano old bootloader preset is
  `arduino:avr:nano:cpu=atmega328old`.
- External editor run suspends/resumes the terminal
  (`SceneManager::suspend_terminal()`); graphical editors need `--wait`.

## Third-party engine

- `third_party/GuayabaTUIEngine` is a **Git submodule** pinned to
  `v1.4.0-alpha`. Run `git submodule update --init --recursive` after clone or
  branch switch. Do not edit files inside the submodule from the app repo:
  prefer fixing app code, and pin a new upstream tag if the engine must change.
  Its `README.md` is the authoritative API guide for scene/node/script, input
  routing, containers, signals, `TabContainer`, overlays, `Theme` and controls.
- App code includes `<guayaba/Guayaba.hpp>` and uses `guayaba::` types. For
  custom `Node`/`Control` subclasses, visibility wrappers mean the overridable
  hooks are `on_update`, `on_draw`, `on_update_layout`, `on_route_input`,
  `on_route_unhandled_input`; scripts such as `AppController` use
  `on_process`/`on_input`/`on_unhandled_input`.
- Engine gotchas hit by this app: `Theme` is not auto-applied (call
  `apply_terminal_theme` after building each scene/overlay, then apply role
  styles); `apply_theme` overwrites Label/Button colors (role styling goes after
  it); `Button::set_text` wraps against the current cached rect, so dynamic
  buttons get `set_text` again on refresh after their HBox cell grows;
  `FocusManager::focus_next()` walks the scene, not overlays; modal overlays
  clear scene unhandled input; `StyleBox` borders need style + color + width
  (and hit `ROUNDED` needs `corner_radius`); `Label`/`Button` min width grows
  with `fit_content`, so dynamic labels use fixed heights + truncated lines.

## Conventions

- User-facing strings, log messages, docs, and commit messages are Spanish;
  identifiers and comments are mixed Spanish/English. UI strings are kept mostly
  ASCII (no accents) for terminal width predictability.
- User-facing keys documented in `README.md` and in the F1 help overlay must
  match `AppController::on_unhandled_input` / overlay key scripts.
- Nothing is generated; `build/`, `build-*/`, and `compile_commands.json` are
  ignored artifacts and should not be committed.
- `third_party/GuayabaTUIEngine` is read-only from this repo; never commit
  changes inside it.
