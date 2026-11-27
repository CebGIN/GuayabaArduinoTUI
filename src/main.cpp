#include <iostream>

#include "App.hpp"
#include "Config.hpp"

int main(int argc, char** argv) {
    gatu::Config config;
    int exit_code = 0;

    if (!gatu::parse_arguments(argc, argv, config, exit_code)) {
        return exit_code;
    }

    return gatu::run_app(config);
}
