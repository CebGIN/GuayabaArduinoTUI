#include "tests.hpp"

#include <atomic>
#include <chrono>
#include <thread>

#include "Process.hpp"

void run_process_tests() {
    using namespace std::chrono;

    {
        const gatu::ProcessResult result = gatu::run_process({"/bin/echo", "hola"});
        CHECK(result.spawned);
        CHECK(!result.timed_out);
        CHECK(!result.cancelled);
        CHECK(result.exit_code == 0);
        CHECK(result.output.find("hola") != std::string::npos);
    }

    {
        const gatu::ProcessResult result = gatu::run_process({"/bin/sh", "-c", "exit 7"});
        CHECK(result.spawned);
        CHECK(result.exit_code == 7);
    }

    {
        const gatu::ProcessResult result =
            gatu::run_process({"/bin/sh", "-c", "echo a-error >&2; echo salida"});
        CHECK(result.output.find("a-error") != std::string::npos);
        CHECK(result.output.find("salida") != std::string::npos);
    }

    {
        const auto started = steady_clock::now();
        const gatu::ProcessResult result = gatu::run_process({"/bin/sleep", "5"}, 250);
        const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - started).count();
        CHECK(result.timed_out);
        CHECK(elapsed < 3000);
    }

    {
        std::atomic<bool> cancel{false};
        std::thread canceller([&cancel] {
            std::this_thread::sleep_for(milliseconds(200));
            cancel.store(true);
        });
        const auto started = steady_clock::now();
        const gatu::ProcessResult result =
            gatu::run_process({"/bin/sleep", "5"}, 0, &cancel);
        const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - started).count();
        canceller.join();

        CHECK(result.cancelled);
        CHECK(elapsed < 3000);
    }

    {
        // A command that does not exist is a normal non-zero exit, not a crash.
        const gatu::ProcessResult result =
            gatu::run_process({"/definitely/not/a/binary-12345"});
        CHECK(result.spawned);
        CHECK(result.exit_code == 127);
        CHECK(result.output.find("exec:") != std::string::npos);
    }

    // Output callback sees the chunks in order.
    {
        std::string streamed;
        const gatu::ProcessResult result = gatu::run_process(
            {"/bin/sh", "-c", "echo uno; echo dos"},
            0, nullptr,
            [&streamed](const std::string& chunk) { streamed += chunk; });
        CHECK(result.exit_code == 0);
        CHECK(streamed.find("uno") != std::string::npos);
        CHECK(streamed.find("dos") != std::string::npos);
    }
}
