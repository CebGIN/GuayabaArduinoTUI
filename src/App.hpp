#ifndef GUAYABA_ARDUINO_TUI_APP_HPP
#define GUAYABA_ARDUINO_TUI_APP_HPP

#include "Config.hpp"

namespace gatu {

// Builds the scene and runs the loop until the user quits.
int run_app(const Config& config);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_APP_HPP
