#include "EditorRunner.hpp"

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace gatu {

EditorRunResult run_in_terminal(const std::vector<std::string>& argv) {
    EditorRunResult result;
    if (argv.empty()) {
        result.error = "comando de editor vacio";
        return result;
    }

    // The pipe reports the exec errno: it is closed on a successful exec, so a
    // read of 4 bytes means exec failed and the child never became the editor.
    int channel[2] = {-1, -1};
    if (pipe(channel) != 0) {
        result.error = std::string("pipe: ") + std::strerror(errno);
        return result;
    }
    fcntl(channel[1], F_SETFD, FD_CLOEXEC);

    std::vector<char*> raw;
    raw.reserve(argv.size() + 1);
    for (const std::string& argument : argv) {
        raw.push_back(const_cast<char*>(argument.c_str()));
    }
    raw.push_back(nullptr);

    const pid_t pid = fork();
    if (pid < 0) {
        result.error = std::string("fork: ") + std::strerror(errno);
        close(channel[0]);
        close(channel[1]);
        return result;
    }

    if (pid == 0) {
        close(channel[0]);
        execvp(raw[0], raw.data());
        const int error = errno;
        ssize_t ignored = write(channel[1], &error, sizeof(error));
        (void)ignored;
        _exit(127);
    }

    close(channel[1]);
    result.launched = true;

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            result.error = std::string("waitpid: ") + std::strerror(errno);
            close(channel[0]);
            return result;
        }
    }

    int exec_error = 0;
    const ssize_t received = read(channel[0], &exec_error, sizeof(exec_error));
    close(channel[0]);

    if (received == static_cast<ssize_t>(sizeof(exec_error))) {
        result.error = "no se pudo ejecutar '" + argv.front() + "': "
            + std::strerror(exec_error);
        return result;
    }

    result.exited = true;
    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
        result.error = "el editor termino por la señal " + std::to_string(WTERMSIG(status));
    }
    return result;
}

} // namespace gatu
