#include "SerialMonitor.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>

#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace gatu {

namespace {

constexpr int MAX_BAUD = 4000000;
constexpr int SEND_TIMEOUT_MS = 1000;

speed_t baud_constant(int baud) {
    switch (baud) {
        case 300: return B300;
        case 1200: return B1200;
        case 2400: return B2400;
        case 4800: return B4800;
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
#ifdef B230400
        case 230400: return B230400;
#endif
#ifdef B460800
        case 460800: return B460800;
#endif
#ifdef B500000
        case 500000: return B500000;
#endif
#ifdef B576000
        case 576000: return B576000;
#endif
#ifdef B921600
        case 921600: return B921600;
#endif
#ifdef B1000000
        case 1000000: return B1000000;
#endif
#ifdef B1500000
        case 1500000: return B1500000;
#endif
#ifdef B2000000
        case 2000000: return B2000000;
#endif
        default: return B0;
    }
}

/*
    Custom baud rates on Linux use termios2/BOTHER. glibc's <termios.h> exposes
    struct termios with a different c_cc layout (NCCS=32) than the kernel's
    termios2, and including <asm/termbits.h> alongside <termios.h> clashes.
    We mirror the kernel struct locally (same size on Linux x86/x86_64/arm) and
    issue TCGETS2/TCSETS2 directly, keeping termios out of the header.
*/
struct KernelTermios2 {
    tcflag_t c_iflag;
    tcflag_t c_oflag;
    tcflag_t c_cflag;
    tcflag_t c_lflag;
    cc_t c_line;
    cc_t c_cc[19];
    speed_t c_ispeed;
    speed_t c_ospeed;
};
static_assert(sizeof(KernelTermios2) == 44, "layout de termios2 inesperado");

constexpr unsigned long kTcgets2 = _IOR('T', 0x2A, KernelTermios2);
constexpr unsigned long kTcsets2 = _IOW('T', 0x2B, KernelTermios2);
constexpr tcflag_t kBhother = 0x00001000;
constexpr tcflag_t kBaudMask = 0x0000100F;

// Bytes that are not valid UTF-8 would break the text matrix; replace them
// instead of dropping the line.
std::string sanitize_utf8(const std::string& input) {
    std::string out;
    out.reserve(input.size());

    std::size_t index = 0;
    while (index < input.size()) {
        const unsigned char lead = static_cast<unsigned char>(input[index]);
        std::size_t needed = 0;
        if (lead < 0x80) {
            needed = 0;
        } else if ((lead & 0xE0) == 0xC0) {
            needed = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            needed = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            needed = 3;
        } else {
            out.push_back('?');
            ++index;
            continue;
        }

        if (index + needed >= input.size()) {
            out.push_back('?');
            ++index;
            continue;
        }

        bool valid = true;
        for (std::size_t offset = 1; offset <= needed; ++offset) {
            if ((static_cast<unsigned char>(input[index + offset]) & 0xC0) != 0x80) {
                valid = false;
                break;
            }
        }

        if (!valid) {
            out.push_back('?');
            ++index;
            continue;
        }

        out.append(input, index, needed + 1);
        index += needed + 1;
    }

    return out;
}

std::string format_timestamp(std::chrono::system_clock::time_point point) {
    using namespace std::chrono;
    milliseconds total = duration_cast<milliseconds>(point.time_since_epoch());
    seconds whole = duration_cast<seconds>(total);
    long long millis = (total - whole).count();
    if (millis < 0) {
        millis += 1000;
        whole -= seconds(1);
    }

    const std::time_t seconds_value = static_cast<std::time_t>(whole.count());
    std::tm local {};
    localtime_r(&seconds_value, &local);

    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "[%02d:%02d:%02d.%03ld] ",
                  local.tm_hour, local.tm_min, local.tm_sec, static_cast<long>(millis));
    return buffer;
}

std::string access_hint(int error_number) {
    if (error_number == EACCES || error_number == EPERM) {
        return " (sin permiso: agrega tu usuario al grupo dialout y vuelve a entrar)";
    }
    if (error_number == EBUSY) {
        return " (el puerto esta ocupado por otro programa)";
    }
    return {};
}

} // namespace

SerialMonitor::~SerialMonitor() {
    stop();
}

bool SerialMonitor::fail(const std::string& message, std::string* error) {
    {
        std::lock_guard<std::mutex> lock(mutex);
        error_text = message;
    }
    if (error != nullptr) *error = message;
    return false;
}

bool SerialMonitor::start(const std::string& port, int baud, std::string* error) {
    stop();

    {
        std::lock_guard<std::mutex> lock(mutex);
        lines.clear();
        error_text.clear();
        paused = false;
    }

    if (baud <= 0) {
        return fail("baudios no validos: " + std::to_string(baud), error);
    }
    if (baud > MAX_BAUD) {
        return fail("baudios fuera de rango: " + std::to_string(baud), error);
    }

    const speed_t speed = baud_constant(baud);
    const bool custom_baud = (speed == B0);

    const int descriptor = open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (descriptor < 0) {
        const int saved_errno = errno;
        return fail("no se pudo abrir " + port + ": " + std::strerror(saved_errno)
                        + access_hint(saved_errno),
                    error);
    }

    struct termios settings;
    if (tcgetattr(descriptor, &settings) != 0) {
        const int saved_errno = errno;
        close(descriptor);
        return fail("tcgetattr(" + port + "): " + std::strerror(saved_errno), error);
    }

    cfmakeraw(&settings);
    settings.c_cflag |= (CLOCAL | CREAD);
    settings.c_cflag &= ~CRTSCTS;
    settings.c_cflag &= ~CSTOPB;
    settings.c_cflag &= ~PARENB;
    settings.c_cflag &= ~CSIZE;
    settings.c_cflag |= CS8;
    settings.c_cc[VMIN] = 0;
    settings.c_cc[VTIME] = 0;
    // For a custom rate, first apply a valid standard rate and the raw flags;
    // TCGETS2/TCSETS2 below replace only the speed with BOTHER.
    const speed_t initial_speed = custom_baud ? B115200 : speed;
    cfsetispeed(&settings, initial_speed);
    cfsetospeed(&settings, initial_speed);

    if (tcsetattr(descriptor, TCSANOW, &settings) != 0) {
        const int saved_errno = errno;
        close(descriptor);
        return fail("tcsetattr(" + port + "): " + std::strerror(saved_errno), error);
    }

    if (custom_baud) {
        KernelTermios2 custom {};
        if (ioctl(descriptor, kTcgets2, &custom) != 0) {
            const int saved_errno = errno;
            close(descriptor);
            return fail("baudios personalizados no soportados en " + port + ": "
                            + std::strerror(saved_errno),
                        error);
        }
        custom.c_cflag &= ~kBaudMask;
        custom.c_cflag |= kBhother;
        custom.c_ispeed = static_cast<speed_t>(baud);
        custom.c_ospeed = static_cast<speed_t>(baud);
        if (ioctl(descriptor, kTcsets2, &custom) != 0) {
            const int saved_errno = errno;
            close(descriptor);
            return fail("no se pudieron configurar " + std::to_string(baud) + " baudios en "
                            + port + ": " + std::strerror(saved_errno),
                        error);
        }
    }

    // Discard what was waiting before we opened: usually the tail of a reset.
    tcflush(descriptor, TCIFLUSH);

    {
        std::lock_guard<std::mutex> lock(mutex);
        current_port = port;
        current_baud = baud;
    }

    {
        std::lock_guard<std::mutex> lock(io_mutex);
        fd = descriptor;
        running.store(true);
    }
    reader = std::thread(&SerialMonitor::reader_loop, this);
    return true;
}

void SerialMonitor::stop() {
    running.store(false);

    if (reader.joinable()) reader.join();

    std::lock_guard<std::mutex> lock(io_mutex);
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

bool SerialMonitor::send(const std::string& text, LineEnding ending, std::string* error) {
    std::string payload = text;
    switch (ending) {
        case LineEnding::None: break;
        case LineEnding::CR: payload.push_back('\r'); break;
        case LineEnding::LF: payload.push_back('\n'); break;
        case LineEnding::CRLF: payload += "\r\n"; break;
    }

    std::lock_guard<std::mutex> lock(io_mutex);
    if (fd < 0 || !running.load()) {
        return fail("puerto no abierto", error);
    }

    const auto deadline = std::chrono::steady_clock::now()
        + std::chrono::milliseconds(SEND_TIMEOUT_MS);
    std::size_t offset = 0;
    while (offset < payload.size()) {
        const ssize_t written = ::write(fd, payload.data() + offset, payload.size() - offset);
        if (written > 0) {
            offset += static_cast<std::size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) continue;
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline) {
                return fail("tiempo de espera agotado al enviar", error);
            }
            const long remaining = static_cast<long>(
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
            struct pollfd descriptor;
            descriptor.fd = fd;
            descriptor.events = POLLOUT;
            descriptor.revents = 0;
            const int ready = poll(&descriptor, 1, remaining > 0 ? static_cast<int>(remaining) : 1);
            if (ready < 0) {
                if (errno == EINTR) continue;
                return fail(std::string("poll al enviar: ") + std::strerror(errno), error);
            }
            if (ready == 0) {
                return fail("tiempo de espera agotado al enviar", error);
            }
            if (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) {
                return fail("no se pudo enviar: puerto desconectado", error);
            }
            continue;
        }
        const int saved_errno = errno;
        return fail(std::string("no se pudo enviar: ") + std::strerror(saved_errno), error);
    }
    return true;
}

void SerialMonitor::set_paused(bool value) {
    std::lock_guard<std::mutex> lock(mutex);
    paused = value;
}

bool SerialMonitor::is_paused() const {
    std::lock_guard<std::mutex> lock(mutex);
    return paused;
}

void SerialMonitor::clear() {
    std::lock_guard<std::mutex> lock(mutex);
    lines.clear();
}

void SerialMonitor::set_timestamps(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex);
    timestamps = enabled;
}

bool SerialMonitor::timestamps_enabled() const {
    std::lock_guard<std::mutex> lock(mutex);
    return timestamps;
}

void SerialMonitor::set_clock(Clock new_clock) {
    std::lock_guard<std::mutex> lock(mutex);
    clock = std::move(new_clock);
}

void SerialMonitor::enqueue_line(std::string line) {
    std::string text = sanitize_utf8(line);
    std::lock_guard<std::mutex> lock(mutex);
    if (timestamps) {
        const std::chrono::system_clock::time_point point =
            clock ? clock() : std::chrono::system_clock::now();
        text = format_timestamp(point) + text;
    }
    lines.push_back(std::move(text));
    if (lines.size() > MAX_LINES) lines.pop_front();
}

void SerialMonitor::reader_loop() {
    std::string buffer;
    char chunk[1024];

    while (running.load()) {
        struct pollfd descriptor;
        descriptor.fd = fd;
        descriptor.events = POLLIN;
        descriptor.revents = 0;

        const int ready = poll(&descriptor, 1, 100);
        if (!running.load()) break;
        if (ready < 0) {
            if (errno == EINTR) continue;
            std::lock_guard<std::mutex> lock(mutex);
            error_text = std::string("poll: ") + std::strerror(errno);
            running.store(false);
            break;
        }
        if (ready == 0) continue;

        const ssize_t got = read(fd, chunk, sizeof(chunk));
        if (got < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            std::lock_guard<std::mutex> lock(mutex);
            error_text = std::string("read: ") + std::strerror(errno);
            running.store(false);
            break;
        }
        if (got == 0) continue;

        buffer.append(chunk, static_cast<std::size_t>(got));

        std::size_t start = 0;
        for (std::size_t index = 0; index < buffer.size(); ++index) {
            if (buffer[index] != '\n' && buffer[index] != '\r') continue;

            if (index > start) {
                enqueue_line(buffer.substr(start, index - start));
            }
            start = index + 1;
        }
        buffer.erase(0, start);

        // A line that never ends should not grow without bound.
        if (buffer.size() > 4096) {
            enqueue_line(buffer);
            buffer.clear();
        }
    }
}

std::string SerialMonitor::port() const {
    std::lock_guard<std::mutex> lock(mutex);
    return current_port;
}

int SerialMonitor::baud() const {
    std::lock_guard<std::mutex> lock(mutex);
    return current_baud;
}

std::string SerialMonitor::last_error() const {
    std::lock_guard<std::mutex> lock(mutex);
    return error_text;
}

std::deque<std::string> SerialMonitor::take_lines() {
    std::lock_guard<std::mutex> lock(mutex);
    if (paused) return {};
    std::deque<std::string> taken;
    taken.swap(lines);
    return taken;
}

} // namespace gatu
