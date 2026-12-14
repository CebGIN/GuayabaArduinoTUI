#ifndef GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP
#define GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace gatu {

// Line ending appended by SerialMonitor::send().
enum class LineEnding { None, CR, LF, CRLF };

/*
    Reads lines from an Arduino serial port on its own thread, and can also
    write bytes back to it.

    Opening the port asserts DTR, so the board resets: that is the same thing the
    Arduino IDE does when it opens the monitor. The reader thread only touches the
    line queue under the mutex; the UI drains it with take_lines().

    termios is confined to the .cpp, keeping the public header plain C++.
*/
class SerialMonitor {
public:
    // Injectable clock used for line timestamps; defaults to system_clock::now().
    using Clock = std::function<std::chrono::system_clock::time_point()>;

    SerialMonitor() = default;
    ~SerialMonitor();

    SerialMonitor(const SerialMonitor&) = delete;
    SerialMonitor& operator=(const SerialMonitor&) = delete;

    // start() stops any previous session, clears queued lines and last_error,
    // and leaves the monitor unpaused. Timestamp configuration is preserved.
    bool start(const std::string& port, int baud, std::string* error = nullptr);
    void stop();

    // Sends text followed by ending to the open port. Writes all bytes; retries
    // on EAGAIN/EINTR with a bounded timeout. Thread-safe with respect to stop()
    // and the reader thread. Returns false and fills error (and last_error) on
    // failure, including when the port is not open.
    bool send(const std::string& text, LineEnding ending = LineEnding::None,
              std::string* error = nullptr);

    // While paused, take_lines() returns empty and received lines keep
    // accumulating in the bounded queue (MAX_LINES); resuming makes them
    // available again.
    void set_paused(bool paused);
    bool is_paused() const;
    // Drops queued lines without closing the port.
    void clear();

    // When enabled, received lines are stored as "[HH:MM:SS.mmm] <line>" using
    // local time, at enqueue time. Disabled by default.
    void set_timestamps(bool enabled);
    bool timestamps_enabled() const;
    // Replaces the timestamp clock; an empty function restores system_clock.
    void set_clock(Clock clock);

    bool is_open() const { return running.load(); }
    std::string port() const;
    int baud() const;
    std::string last_error() const;

    // Hands every line received since the last call to the caller.
    std::deque<std::string> take_lines();

private:
    void reader_loop();
    void enqueue_line(std::string line);
    bool fail(const std::string& message, std::string* error);

    std::atomic<bool> running{false};
    std::thread reader;
    int fd = -1;

    // Serializes send() with stop()/close() of fd.
    mutable std::mutex io_mutex;

    mutable std::mutex mutex;
    std::deque<std::string> lines;
    std::string current_port;
    int current_baud = 9600;
    std::string error_text;
    bool paused = false;
    bool timestamps = false;
    Clock clock;

    static constexpr std::size_t MAX_LINES = 1000;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_SERIALMONITOR_HPP
