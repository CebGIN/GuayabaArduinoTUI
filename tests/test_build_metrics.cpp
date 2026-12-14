#include "tests.hpp"

#include "BuildMetrics.hpp"

#include <cmath>
#include <string>

namespace {

bool approx(double lhs, double rhs) {
    return std::fabs(lhs - rhs) < 1e-9;
}

} // namespace

void run_build_metrics_tests() {
    // Salida real de arduino-cli para un Nano AVR (arduino:avr 1.8.6).
    const std::string avr_spanish =
        "El Sketch usa 444 bytes (1%) del espacio de almacenamiento de programa. "
        "El máximo es 30720 bytes.\n"
        "Las variables Globales usan 9 bytes (0%) de la memoria dinámica, "
        "dejando 2039 bytes para las variables locales. El máximo es 2048 bytes.\n";

    const gatu::BuildMetrics avr = gatu::parse_build_metrics(avr_spanish, 1.75);
    CHECK(avr.memory.known);
    CHECK(avr.memory.flash_used == 444);
    CHECK(avr.memory.flash_max == 30720);
    CHECK(avr.memory.ram_used == 9);
    CHECK(avr.memory.ram_max == 2048);
    CHECK(approx(avr.flash_percent, 100.0 * 444.0 / 30720.0));
    CHECK(approx(avr.ram_percent, 100.0 * 9.0 / 2048.0));
    CHECK(approx(avr.duration_seconds, 1.75));
    CHECK(!avr.has_previous);
    CHECK(!avr.has_flash_delta);
    CHECK(!avr.has_ram_delta);

    // Salida real de arduino-cli para ESP32 (esp32:esp32 4.0.0).
    const std::string esp32_spanish =
        "El Sketch usa 259733 bytes (19%) del espacio de almacenamiento de "
        "programa. El máximo es 1310720 bytes.\n"
        "Las variables Globales usan 22804 bytes (6%) de la memoria dinámica, "
        "dejando 304876 bytes para las variables locales. El máximo es 327680 "
        "bytes.\n";

    const gatu::BuildMetrics esp32 = gatu::parse_build_metrics(esp32_spanish);
    CHECK(esp32.memory.known);
    CHECK(esp32.memory.flash_used == 259733);
    CHECK(esp32.memory.flash_max == 1310720);
    CHECK(esp32.memory.ram_used == 22804);
    CHECK(esp32.memory.ram_max == 327680);
    CHECK(approx(esp32.flash_percent, 100.0 * 259733.0 / 1310720.0));
    CHECK(approx(esp32.ram_percent, 100.0 * 22804.0 / 327680.0));
    CHECK(approx(esp32.duration_seconds, 0.0));

    // Salida en ingles con secuencias ANSI.
    const std::string english_ansi =
        "\x1b[0;32mSketch uses 1024 bytes (3%) of program storage space. Maximum "
        "is 32256 bytes.\x1b[0m\n"
        "\x1b[0;32mGlobal variables use 20 bytes (0%) of dynamic memory, leaving "
        "2028 bytes for local variables. Maximum is 2048 bytes.\x1b[0m\n";

    const gatu::BuildMetrics english = gatu::parse_build_metrics(english_ansi, 2.0);
    CHECK(english.memory.known);
    CHECK(english.memory.flash_used == 1024);
    CHECK(english.memory.flash_max == 32256);
    CHECK(english.memory.ram_used == 20);
    CHECK(english.memory.ram_max == 2048);
    CHECK(approx(english.flash_percent, 100.0 * 1024.0 / 32256.0));
    CHECK(approx(english.ram_percent, 100.0 * 20.0 / 2048.0));

    // Log sin lineas de memoria (error de compilacion).
    const gatu::BuildMetrics failed =
        gatu::parse_build_metrics("/tmp/x.ino:1:2: error: boom\n", 0.5);
    CHECK(!failed.memory.known);
    CHECK(failed.memory.flash_used == -1);
    CHECK(failed.memory.flash_max == -1);
    CHECK(failed.memory.ram_used == -1);
    CHECK(failed.memory.ram_max == -1);
    CHECK(failed.flash_percent == -1.0);
    CHECK(failed.ram_percent == -1.0);
    CHECK(approx(failed.duration_seconds, 0.5));

    // Maximo 0 o desconocido: porcentaje -1, sin division por cero.
    const std::string zero_max =
        "Sketch uses 128 bytes (0%) of program storage space. Maximum is 0 bytes.\n"
        "Global variables use 0 bytes (0%) of dynamic memory. Maximum is 0 bytes.\n";
    const gatu::BuildMetrics zero = gatu::parse_build_metrics(zero_max);
    CHECK(zero.memory.known);
    CHECK(zero.memory.flash_used == 128);
    CHECK(zero.memory.flash_max == 0);
    CHECK(zero.memory.ram_used == 0);
    CHECK(zero.memory.ram_max == 0);
    CHECK(zero.flash_percent == -1.0);
    CHECK(zero.ram_percent == -1.0);

    const std::string no_max =
        "Sketch uses 500 bytes (2%) of program storage space.\n"
        "Global variables use 20 bytes (0%) of dynamic memory, leaving 2028 "
        "bytes for local variables.\n";
    const gatu::BuildMetrics deduced = gatu::parse_build_metrics(no_max);
    CHECK(deduced.memory.known);
    CHECK(deduced.memory.flash_used == 500);
    CHECK(deduced.memory.flash_max == -1);
    CHECK(deduced.memory.ram_used == 20);
    CHECK(deduced.memory.ram_max == 2048);
    CHECK(deduced.flash_percent == -1.0);
    CHECK(approx(deduced.ram_percent, 100.0 * 20.0 / 2048.0));

    // Mismo caso en espanol, sin maximo explicito.
    const std::string spanish_no_max =
        "El Sketch usa 600 bytes.\n"
        "Las variables Globales usan 30 bytes de la memoria dinámica, dejando "
        "2018 bytes para las variables locales.\n";
    const gatu::BuildMetrics spanish_deduced =
        gatu::parse_build_metrics(spanish_no_max);
    CHECK(spanish_deduced.memory.known);
    CHECK(spanish_deduced.memory.flash_used == 600);
    CHECK(spanish_deduced.memory.flash_max == -1);
    CHECK(spanish_deduced.memory.ram_used == 30);
    CHECK(spanish_deduced.memory.ram_max == 2048);

    // RAM sin maximo ni bytes restantes: maximo desconocido.
    const gatu::BuildMetrics ram_unknown_max = gatu::parse_build_metrics(
        "Global variables use 20 bytes of dynamic memory.\n");
    CHECK(ram_unknown_max.memory.known);
    CHECK(ram_unknown_max.memory.ram_used == 20);
    CHECK(ram_unknown_max.memory.ram_max == -1);
    CHECK(ram_unknown_max.ram_percent == -1.0);

    // Formato alterno de resumen (estilo Flash:/RAM: used X bytes from Y bytes).
    const std::string alternate =
        "RAM:   [=         ]   6.5% (used 22804 bytes from 327680 bytes)\n"
        "Flash: [==        ]  19.8% (used 259733 bytes from 1310720 bytes)\n";
    const gatu::BuildMetrics alternate_metrics =
        gatu::parse_build_metrics(alternate);
    CHECK(alternate_metrics.memory.known);
    CHECK(alternate_metrics.memory.flash_used == 259733);
    CHECK(alternate_metrics.memory.flash_max == 1310720);
    CHECK(alternate_metrics.memory.ram_used == 22804);
    CHECK(alternate_metrics.memory.ram_max == 327680);
    CHECK(approx(alternate_metrics.flash_percent,
                 100.0 * 259733.0 / 1310720.0));
    CHECK(approx(alternate_metrics.ram_percent, 100.0 * 22804.0 / 327680.0));

    // Helpers de formateo.
    CHECK(gatu::format_bytes(-1) == "?");
    CHECK(gatu::format_bytes(924) == "924 B");
    CHECK(gatu::format_delta(0, false) == "sin referencia");
    CHECK(gatu::format_delta(12, true) == "+12 B");
    CHECK(gatu::format_delta(-8, true) == "-8 B");
    CHECK(gatu::format_delta(0, true) == "0 B");

    // Tracker: primer build sin delta, luego deltas positivos y negativos.
    gatu::BuildMetricsTracker tracker;
    CHECK(!tracker.has("A"));
    CHECK(!tracker.last("A").has_value());

    const gatu::BuildMetrics first = tracker.record("A", avr_spanish, 2.5);
    CHECK(!first.has_previous);
    CHECK(!first.has_flash_delta);
    CHECK(!first.has_ram_delta);
    CHECK(first.memory.flash_used == 444);
    CHECK(approx(first.duration_seconds, 2.5));
    CHECK(tracker.has("A"));
    CHECK(tracker.last("A").has_value());
    CHECK(tracker.last("A")->memory.ram_used == 9);

    const std::string avr_grown =
        "El Sketch usa 600 bytes (1%) del espacio de almacenamiento de programa. "
        "El máximo es 30720 bytes.\n"
        "Las variables Globales usan 42 bytes (2%) de la memoria dinámica, "
        "dejando 2006 bytes para las variables locales. El máximo es 2048 bytes.\n";
    const gatu::BuildMetrics second = tracker.record("A", avr_grown, 1.2);
    CHECK(second.has_previous);
    CHECK(second.has_flash_delta);
    CHECK(second.flash_delta == 156);
    CHECK(second.has_ram_delta);
    CHECK(second.ram_delta == 33);
    CHECK(approx(second.duration_seconds, 1.2));

    const std::string avr_small =
        "El Sketch usa 400 bytes (1%) del espacio de almacenamiento de programa. "
        "El máximo es 30720 bytes.\n"
        "Las variables Globales usan 8 bytes (0%) de la memoria dinámica, "
        "dejando 2040 bytes para las variables locales. El máximo es 2048 bytes.\n";
    const gatu::BuildMetrics third = tracker.record("A", avr_small, 0.9);
    CHECK(third.has_previous);
    CHECK(third.has_flash_delta);
    CHECK(third.flash_delta == -200);
    CHECK(third.has_ram_delta);
    CHECK(third.ram_delta == -34);

    // Claves distintas no se mezclan.
    const gatu::BuildMetrics other = tracker.record("B", esp32_spanish, 5.0);
    CHECK(!other.has_previous);
    CHECK(!other.has_flash_delta);
    CHECK(!other.has_ram_delta);
    CHECK(tracker.last("A")->memory.ram_used == 8);
    CHECK(tracker.last("B")->memory.ram_used == 22804);

    const gatu::BuildMetrics fourth = tracker.record("A", avr_spanish, 1.0);
    CHECK(fourth.has_previous);
    CHECK(fourth.has_flash_delta);
    CHECK(fourth.flash_delta == 44);
    CHECK(fourth.has_ram_delta);
    CHECK(fourth.ram_delta == 1);

    // Un build fallido guarda solo `known=false` y no produce deltas.
    const gatu::BuildMetrics failed_record =
        tracker.record("A", "error: no compila\n", 0.3);
    CHECK(failed_record.has_previous);
    CHECK(!failed_record.memory.known);
    CHECK(!failed_record.has_flash_delta);
    CHECK(!failed_record.has_ram_delta);
    const gatu::BuildMetrics after_failure =
        tracker.record("A", avr_spanish, 1.0);
    CHECK(after_failure.has_previous);
    CHECK(!after_failure.has_flash_delta);
    CHECK(!after_failure.has_ram_delta);

    // Metricas parciales: solo se marca el delta disponible.
    tracker.record("C",
                   "Sketch uses 100 bytes (1%) of program storage space. "
                   "Maximum is 1000 bytes.\n",
                   0.1);
    const gatu::BuildMetrics partial = tracker.record(
        "C",
        "Sketch uses 120 bytes (1%) of program storage space. Maximum is 1000 "
        "bytes.\n"
        "Global variables use 10 bytes (1%) of dynamic memory. Maximum is 1000 "
        "bytes.\n",
        0.1);
    CHECK(partial.has_previous);
    CHECK(partial.has_flash_delta);
    CHECK(partial.flash_delta == 20);
    CHECK(!partial.has_ram_delta);

    // Reset por clave y global.
    tracker.reset("A");
    CHECK(!tracker.has("A"));
    CHECK(!tracker.last("A").has_value());
    CHECK(tracker.has("B"));
    const gatu::BuildMetrics after_reset =
        tracker.record("A", avr_spanish, 1.0);
    CHECK(!after_reset.has_previous);
    tracker.reset();
    CHECK(!tracker.has("A"));
    CHECK(!tracker.has("B"));
    CHECK(!tracker.has("C"));
}
