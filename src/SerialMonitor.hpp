#ifndef GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP
#define GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace gatu {

/*
    Reads lines from an Arduino serial port on its own thread.

    Opening the port asserts DTR, so the board resets: that is the same thing the
    Arduino IDE does when it opens the monitor. The reader thread only touches the
    line queue under the mutex; the UI drains it with take_lines().

    termios is confined to the .cpp, keeping the public header plain C++.
*/
class SerialMonitor {
public:
    SerialMonitor() = default;
    ~SerialMonitor();

    SerialMonitor(const SerialMonitor&) = delete;
    SerialMonitor& operator=(const SerialMonitor&) = delete;

    bool start(const std::string& port, int baud, std::string* error = nullptr);
    void stop();

    bool is_open() const { return running.load(); }
    std::string port() const;
    int baud() const;
    std::string last_error() const;

    // Hands every line received since the last call to the caller.
    std::deque<std::string> take_lines();

private:
    void reader_loop();

    std::atomic<bool> running{false};
    std::thread reader;
    int fd = -1;

    mutable std::mutex mutex;
    std::deque<std::string> lines;
    std::string current_port;
    int current_baud = 9600;
    std::string error_text;

    static constexpr std::size_t MAX_LINES = 1000;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP
