#include "tests.hpp"

#include <chrono>
#include <thread>

#include <pty.h>
#include <unistd.h>

#include "SerialMonitor.hpp"

void run_serial_tests() {
    int master = -1;
    int slave = -1;
    char slave_name[256] = {0};

    CHECK(openpty(&master, &slave, slave_name, nullptr, nullptr) == 0);
    close(slave); // the monitor opens its own descriptor

    gatu::SerialMonitor monitor;
    std::string error;
    CHECK(monitor.start(slave_name, 9600, &error));
    CHECK(monitor.is_open());
    CHECK(monitor.port() == slave_name);
    CHECK(monitor.baud() == 9600);

    const std::string payload = "hola\nmundo\r\ntercera linea";
    CHECK(write(master, payload.data(), payload.size()) == static_cast<ssize_t>(payload.size()));

    std::this_thread::sleep_for(std::chrono::milliseconds(350));

    std::deque<std::string> lines = monitor.take_lines();
    CHECK(lines.size() == 2);
    CHECK(lines[0] == "hola");
    CHECK(lines[1] == "mundo");

    // An unterminated line is flushed once its buffer grows, but a second take
    // right away must be empty: the queue was drained.
    CHECK(monitor.take_lines().empty());

    monitor.stop();
    CHECK(!monitor.is_open());

    // Invalid baudios are rejected before touching the port.
    std::string baud_error;
    CHECK(!monitor.start(slave_name, 12345, &baud_error));
    CHECK(!baud_error.empty());

    close(master);
}
