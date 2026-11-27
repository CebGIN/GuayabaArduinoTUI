#include "Process.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace gatu {

namespace {

void append_output(ProcessResult& result, const char* data, std::size_t size,
                   const std::function<void(const std::string&)>& on_output,
                   std::size_t max_output) {
    if (size == 0) return;

    const std::string chunk(data, size);
    if (on_output) on_output(chunk);

    if (result.output.size() < max_output) {
        const std::size_t room = max_output - result.output.size();
        result.output.append(chunk, 0, std::min(room, chunk.size()));
        if (chunk.size() > room) result.output += "\n[salida truncada]\n";
    }
}

void signal_group(pid_t pid, int signal_number) {
    if (pid <= 0) return;
    kill(-pid, signal_number);
    kill(pid, signal_number);
}

using Clock = std::chrono::steady_clock;

} // namespace

ProcessResult run_process(const std::vector<std::string>& argv,
                          int timeout_ms,
                          std::atomic<bool>* cancel,
                          const std::function<void(const std::string&)>& on_output,
                          std::size_t max_output) {
    ProcessResult result;

    if (argv.empty()) {
        result.spawn_error = "argv vacio";
        return result;
    }

    int pipe_fds[2] = {-1, -1};
    if (pipe(pipe_fds) != 0) {
        result.spawn_error = std::string("pipe: ") + std::strerror(errno);
        return result;
    }

    std::vector<char*> raw_argv;
    raw_argv.reserve(argv.size() + 1);
    for (const std::string& argument : argv) {
        raw_argv.push_back(const_cast<char*>(argument.c_str()));
    }
    raw_argv.push_back(nullptr);

    const pid_t pid = fork();
    if (pid < 0) {
        result.spawn_error = std::string("fork: ") + std::strerror(errno);
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return result;
    }

    if (pid == 0) {
        // Child: own session so the whole job can be killed as a group.
        setsid();
        dup2(pipe_fds[1], STDOUT_FILENO);
        dup2(pipe_fds[1], STDERR_FILENO);
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        execvp(raw_argv[0], raw_argv.data());

        // If exec returns, write the reason to the pipe and leave. _exit avoids
        // flushing the parent's buffers twice.
        const std::string message = std::string("exec: ") + std::strerror(errno) + "\n";
        (void)!write(STDERR_FILENO, message.data(), message.size());
        _exit(127);
    }

    // Parent.
    result.spawned = true;
    close(pipe_fds[1]);

    const Clock::time_point started = Clock::now();
    Clock::time_point term_sent_at{};
    bool term_sent = false;
    bool killed_hard = false;
    int status = 0;

    char buffer[4096];
    while (true) {
        if (!term_sent) {
            const bool cancel_requested = cancel != nullptr && cancel->load();
            const bool timed_out = timeout_ms > 0
                && std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count()
                       > timeout_ms;

            if (cancel_requested || timed_out) {
                result.cancelled = cancel_requested;
                result.timed_out = timed_out;
                signal_group(pid, SIGTERM);

                // Close our read end so a child that inherited nothing cannot
                // keep the loop alive once it dies.
                term_sent = true;
                term_sent_at = Clock::now();
            }
        } else if (!killed_hard) {
            const auto since_term = std::chrono::duration_cast<std::chrono::milliseconds>(
                Clock::now() - term_sent_at).count();
            if (since_term > 700) {
                signal_group(pid, SIGKILL);
                killed_hard = true;
            }
        }

        struct pollfd descriptor;
        descriptor.fd = pipe_fds[0];
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        const int ready = poll(&descriptor, 1, 100);

        if (ready > 0) {
            const ssize_t got = read(pipe_fds[0], buffer, sizeof(buffer));
            if (got > 0) {
                append_output(result, buffer, static_cast<std::size_t>(got), on_output, max_output);
            }
        }

        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) {
            // Drain whatever is still buffered in the pipe, then leave.
            while (true) {
                const ssize_t got = read(pipe_fds[0], buffer, sizeof(buffer));
                if (got <= 0) break;
                append_output(result, buffer, static_cast<std::size_t>(got), on_output, max_output);
            }
            break;
        }
    }

    close(pipe_fds[0]);

    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
    } else {
        result.exit_code = -1;
    }

    return result;
}

std::string quote_argv(const std::vector<std::string>& argv) {
    std::string line;
    for (const std::string& argument : argv) {
        if (!line.empty()) line += " ";
        bool needs_quotes = argument.empty();
        for (char c : argument) {
            if (c == ' ' || c == '\t' || c == '"' || c == '\'' || c == '$') {
                needs_quotes = true;
                break;
            }
        }
        if (!needs_quotes) {
            line += argument;
            continue;
        }
        line += '"';
        for (char c : argument) {
            if (c == '"' || c == '\\') line += '\\';
            line += c;
        }
        line += '"';
    }
    return line;
}

} // namespace gatu
