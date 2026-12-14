#include "tests.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <ctime>
#include <deque>
#include <string>
#include <thread>

#include <poll.h>
#include <pty.h>
#include <unistd.h>

#include "SerialMonitor.hpp"

namespace {

struct Pty {
    int master = -1;
    std::string slave_name;

    Pty() {
        int slave = -1;
        char name[256] = {0};
        CHECK(openpty(&master, &slave, name, nullptr, nullptr) == 0);
        close(slave); // the monitor opens its own descriptor
        slave_name = name;
    }

    ~Pty() {
        if (master >= 0) close(master);
    }
};

void write_all(int fd, const std::string& data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t written = write(fd, data.data() + offset, data.size() - offset);
        if (written > 0) {
            offset += static_cast<std::size_t>(written);
            continue;
        }
        CHECK(written < 0);
        CHECK(errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK);
        struct pollfd descriptor;
        descriptor.fd = fd;
        descriptor.events = POLLOUT;
        descriptor.revents = 0;
        CHECK(poll(&descriptor, 1, 1000) > 0);
    }
}

std::string read_master(int fd, std::size_t wanted, int timeout_ms) {
    std::string out;
    const auto deadline = std::chrono::steady_clock::now()
        + std::chrono::milliseconds(timeout_ms);
    while (out.size() < wanted) {
        const auto now = std::chrono::steady_clock::now();
        const long remaining = static_cast<long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        if (remaining <= 0) break;

        struct pollfd descriptor;
        descriptor.fd = fd;
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        const int ready = poll(&descriptor, 1, static_cast<int>(remaining));
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) break;

        char buffer[256];
        const ssize_t got = read(fd, buffer, sizeof(buffer));
        if (got > 0) {
            out.append(buffer, static_cast<std::size_t>(got));
        } else if (got < 0 && errno != EINTR && errno != EAGAIN) {
            break;
        }
    }
    return out;
}

std::deque<std::string> collect_lines(gatu::SerialMonitor& monitor,
                                      std::size_t wanted,
                                      int timeout_ms) {
    std::deque<std::string> all;
    const auto deadline = std::chrono::steady_clock::now()
        + std::chrono::milliseconds(timeout_ms);
    while (all.size() < wanted) {
        std::deque<std::string> chunk = monitor.take_lines();
        for (std::string& line : chunk) all.push_back(std::move(line));
        if (all.size() >= wanted) break;
        if (std::chrono::steady_clock::now() >= deadline) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return all;
}

void sleep_ms(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

void test_receive_and_stop() {
    Pty pty;
    gatu::SerialMonitor monitor;
    std::string error;
    CHECK(!monitor.timestamps_enabled());
    CHECK(!monitor.is_paused());
    CHECK(monitor.start(pty.slave_name, 9600, &error));
    CHECK(monitor.is_open());
    CHECK(monitor.port() == pty.slave_name);
    CHECK(monitor.baud() == 9600);

    write_all(pty.master, "hola\nmundo\r\ntercera linea");
    std::deque<std::string> lines = collect_lines(monitor, 2, 1000);
    CHECK(lines.size() == 2);
    CHECK(lines[0] == "hola");
    CHECK(lines[1] == "mundo");

    // A second take right away must be empty: the queue was drained.
    CHECK(monitor.take_lines().empty());

    monitor.stop();
    CHECK(!monitor.is_open());

    // Invalid baudios are rejected before touching the port.
    for (int bad : {0, -9600, 4000001, 2147483647}) {
        std::string baud_error;
        CHECK(!monitor.start(pty.slave_name, bad, &baud_error));
        CHECK(!baud_error.empty());
        CHECK(!monitor.is_open());
    }

    // A port that does not exist gives a readable error.
    std::string missing_error;
    CHECK(!monitor.start("/dev/guayaba-no-existe", 9600, &missing_error));
    CHECK(!missing_error.empty());
}

void test_send_line_endings() {
    Pty pty;
    gatu::SerialMonitor monitor;
    std::string error;
    CHECK(monitor.start(pty.slave_name, 9600, &error));

    CHECK(monitor.send("A", gatu::LineEnding::None));
    CHECK(monitor.send("B", gatu::LineEnding::CR));
    CHECK(monitor.send("C", gatu::LineEnding::LF));
    CHECK(monitor.send("D", gatu::LineEnding::CRLF));
    CHECK(monitor.send(""));

    const std::string expected = "AB\rC\nD\r\n";
    const std::string got = read_master(pty.master, expected.size(), 1000);
    CHECK(got == expected);

    // Nothing extra was written.
    CHECK(read_master(pty.master, 1, 50).empty());

    // Echo from the master back through the monitor queue.
    write_all(pty.master, "ping\r\n");
    std::deque<std::string> lines = collect_lines(monitor, 1, 1000);
    CHECK(lines.size() == 1);
    CHECK(lines[0] == "ping");
    CHECK(monitor.send("pong", gatu::LineEnding::CRLF, &error));
    CHECK(read_master(pty.master, 6, 1000) == "pong\r\n");

    monitor.stop();
}

void test_send_closed_port() {
    gatu::SerialMonitor monitor;
    std::string error;
    CHECK(!monitor.send("x", gatu::LineEnding::None, &error));
    CHECK(!error.empty());
    CHECK(!monitor.last_error().empty());

    Pty pty;
    CHECK(monitor.start(pty.slave_name, 9600));
    monitor.stop();
    std::string closed_error;
    CHECK(!monitor.send("x", gatu::LineEnding::CRLF, &closed_error));
    CHECK(!closed_error.empty());
}

void test_timestamps() {
    Pty pty;
    gatu::SerialMonitor monitor;
    std::string error;

    // Default off: no prefix.
    CHECK(monitor.start(pty.slave_name, 9600, &error));
    write_all(pty.master, "sin sello\n");
    std::deque<std::string> plain = collect_lines(monitor, 1, 1000);
    CHECK(plain.size() == 1);
    CHECK(plain[0] == "sin sello");
    monitor.stop();

    // Fixed local time 03:04:05.678; mktime compensates for the local TZ.
    std::tm local {};
    local.tm_year = 126;
    local.tm_mon = 0;
    local.tm_mday = 2;
    local.tm_hour = 3;
    local.tm_min = 4;
    local.tm_sec = 5;
    local.tm_isdst = -1;
    const std::time_t base = std::mktime(&local);
    CHECK(base != static_cast<std::time_t>(-1));
    const auto fixed = std::chrono::system_clock::from_time_t(base)
        + std::chrono::milliseconds(678);
    monitor.set_clock([fixed] { return fixed; });
    monitor.set_timestamps(true);
    CHECK(monitor.timestamps_enabled());

    CHECK(monitor.start(pty.slave_name, 9600, &error));
    write_all(pty.master, "uno\n");
    std::deque<std::string> stamped = collect_lines(monitor, 1, 1000);
    CHECK(stamped.size() == 1);
    CHECK(stamped[0] == "[03:04:05.678] uno");

    // start() resets pause and queue but keeps timestamps configured.
    monitor.set_paused(true);
    monitor.stop();
    CHECK(monitor.start(pty.slave_name, 9600, &error));
    CHECK(!monitor.is_paused());
    CHECK(monitor.timestamps_enabled());
    write_all(pty.master, "dos\r\n");
    std::deque<std::string> stamped2 = collect_lines(monitor, 1, 1000);
    CHECK(stamped2.size() == 1);
    CHECK(stamped2[0] == "[03:04:05.678] dos");
    monitor.stop();

    monitor.set_timestamps(false);
    CHECK(!monitor.timestamps_enabled());
}

void test_pause_clear_and_limit() {
    Pty pty;
    gatu::SerialMonitor monitor;
    std::string error;
    CHECK(monitor.start(pty.slave_name, 9600, &error));

    monitor.set_paused(true);
    CHECK(monitor.is_paused());
    write_all(pty.master, "p1\np2\n");
    sleep_ms(150);
    CHECK(monitor.take_lines().empty());

    monitor.set_paused(false);
    CHECK(!monitor.is_paused());
    std::deque<std::string> resumed = collect_lines(monitor, 2, 1000);
    CHECK(resumed.size() == 2);
    CHECK(resumed[0] == "p1");
    CHECK(resumed[1] == "p2");

    // clear() drops pending lines without closing the port.
    write_all(pty.master, "c1\nc2\n");
    sleep_ms(150);
    monitor.clear();
    CHECK(monitor.take_lines().empty());
    CHECK(monitor.is_open());
    write_all(pty.master, "c3\n");
    std::deque<std::string> after_clear = collect_lines(monitor, 1, 1000);
    CHECK(after_clear.size() == 1);
    CHECK(after_clear[0] == "c3");

    // While paused the queue grows only up to MAX_LINES (1000).
    monitor.set_paused(true);
    std::string burst;
    for (int index = 0; index < 1050; ++index) {
        burst += "l" + std::to_string(index) + "\n";
    }
    write_all(pty.master, burst);
    // Wait for the reader to drain the pty into the bounded queue.
    sleep_ms(350);
    CHECK(monitor.take_lines().empty());

    monitor.set_paused(false);
    std::deque<std::string> capped = monitor.take_lines();
    CHECK(capped.size() == 1000);
    CHECK(capped.front() == "l50");
    CHECK(capped.back() == "l1049");

    // clear() works while paused too.
    monitor.set_paused(true);
    write_all(pty.master, "borrar\n");
    sleep_ms(150);
    monitor.clear();
    monitor.set_paused(false);
    CHECK(monitor.take_lines().empty());

    monitor.stop();
}

void test_baud_rates() {
    Pty pty;
    gatu::SerialMonitor monitor;

    for (int baud : {115200, 921600}) {
        std::string error;
        CHECK(monitor.start(pty.slave_name, baud, &error));
        CHECK(monitor.baud() == baud);
        CHECK(monitor.is_open());
        write_all(pty.master, "ok\n");
        std::deque<std::string> lines = collect_lines(monitor, 1, 1000);
        CHECK(lines.size() == 1);
        CHECK(lines[0] == "ok");
        monitor.stop();
    }

    // Custom baud rate through termios2/BOTHER; if the pty driver rejects it,
    // at least require a readable error.
    std::string custom_error;
    if (monitor.start(pty.slave_name, 250000, &custom_error)) {
        CHECK(monitor.baud() == 250000);
        CHECK(monitor.is_open());
        monitor.stop();
    } else {
        CHECK(!custom_error.empty());
    }
}

} // namespace

void run_serial_tests() {
    test_receive_and_stop();
    test_send_line_endings();
    test_send_closed_port();
    test_timestamps();
    test_pause_clear_and_limit();
    test_baud_rates();
}
