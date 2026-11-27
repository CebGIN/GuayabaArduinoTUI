#include "SerialMonitor.hpp"

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace gatu {

namespace {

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
        default: return B0;
    }
}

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

bool SerialMonitor::start(const std::string& port, int baud, std::string* error) {
    stop();

    const speed_t speed = baud_constant(baud);
    if (speed == B0) {
        error_text = "baudios no soportados: " + std::to_string(baud);
        if (error != nullptr) *error = error_text;
        return false;
    }

    const int descriptor = open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (descriptor < 0) {
        const int saved_errno = errno;
        error_text = "no se pudo abrir " + port + ": " + std::strerror(saved_errno)
            + access_hint(saved_errno);
        if (error != nullptr) *error = error_text;
        return false;
    }

    struct termios settings;
    if (tcgetattr(descriptor, &settings) != 0) {
        const int saved_errno = errno;
        close(descriptor);
        error_text = "tcgetattr(" + port + "): " + std::strerror(saved_errno);
        if (error != nullptr) *error = error_text;
        return false;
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
    cfsetispeed(&settings, speed);
    cfsetospeed(&settings, speed);

    if (tcsetattr(descriptor, TCSANOW, &settings) != 0) {
        const int saved_errno = errno;
        close(descriptor);
        error_text = "tcsetattr(" + port + "): " + std::strerror(saved_errno);
        if (error != nullptr) *error = error_text;
        return false;
    }

    // Discard what was waiting before we opened: usually the tail of a reset.
    tcflush(descriptor, TCIFLUSH);

    {
        std::lock_guard<std::mutex> lock(mutex);
        lines.clear();
        current_port = port;
        current_baud = baud;
        error_text.clear();
    }

    fd = descriptor;
    running.store(true);
    reader = std::thread(&SerialMonitor::reader_loop, this);
    return true;
}

void SerialMonitor::stop() {
    running.store(false);

    if (reader.joinable()) reader.join();

    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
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
                std::lock_guard<std::mutex> lock(mutex);
                lines.push_back(sanitize_utf8(buffer.substr(start, index - start)));
                if (lines.size() > MAX_LINES) lines.pop_front();
            }
            start = index + 1;
        }
        buffer.erase(0, start);

        // A line that never ends should not grow without bound.
        if (buffer.size() > 4096) {
            std::lock_guard<std::mutex> lock(mutex);
            lines.push_back(sanitize_utf8(buffer));
            if (lines.size() > MAX_LINES) lines.pop_front();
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
    std::deque<std::string> taken;
    taken.swap(lines);
    return taken;
}

} // namespace gatu
