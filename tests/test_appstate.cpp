#include "tests.hpp"

#include "AppState.hpp"

void run_appstate_tests() {
    gatu::SharedState state;

    CHECK(state.job_snapshot().generation == 0);
    CHECK(state.job_snapshot().state == gatu::JobState::Idle);

    state.start_job("compilar", "uno.ino");
    const gatu::JobInfo first = state.job_snapshot();
    CHECK(first.state == gatu::JobState::Running);
    CHECK(first.action == "compilar");
    CHECK(first.target == "uno.ino");
    CHECK(first.generation > 0);
    const std::uint64_t first_generation = first.generation;

    state.finish_job(gatu::JobState::Success, "ok", 0);
    const std::uint64_t finished_generation = state.job_snapshot().generation;
    CHECK(finished_generation > first_generation);
    CHECK(state.job_snapshot().state == gatu::JobState::Success);

    // Un trabajo nuevo conserva la generacion anterior y sigue creciendo, para
    // que la UI nunca confunda un job rapido con el anterior.
    state.start_job("subir", "dos.ino");
    const gatu::JobInfo second = state.job_snapshot();
    CHECK(second.state == gatu::JobState::Running);
    CHECK(second.generation > finished_generation);
    CHECK(second.action == "subir");
    CHECK(second.target == "dos.ino");
    CHECK(second.log.empty());
    CHECK(second.exit_code == 0);

    state.set_job_message("preparando");
    CHECK(state.job_snapshot().message == "preparando");
    const std::uint64_t message_generation = state.job_snapshot().generation;
    CHECK(message_generation > second.generation);

    state.append_job_log("hola\n");
    CHECK(state.job_snapshot().log == "hola\n");
    CHECK(state.job_snapshot().generation == message_generation);
}
