#include "tests.hpp"

#include <chrono>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "BoardCatalog.hpp"

namespace {

using namespace std::chrono;

// Muestra del esquema real de `arduino-cli board listall --format json`.
const char* kSampleJson = R"json({
  "boards": [
    {
      "name": "Arduino Uno",
      "fqbn": "arduino:avr:uno",
      "platform": {
        "metadata": {
          "id": "arduino:avr",
          "maintainer": "Arduino",
          "manually_installed": true,
          "indexed": true
        },
        "release": {
          "name": "Arduino AVR Boards",
          "version": "1.8.6",
          "types": ["Arduino"],
          "installed": true
        }
      }
    },
    {
      "name": "Arduino Uno WiFi",
      "fqbn": "arduino:avr:unowifi",
      "platform": {
        "metadata": {"id": "arduino:avr"},
        "release": {"name": "Arduino AVR Boards", "version": "1.8.6"}
      }
    },
    {
      "name": "Arduino Nano",
      "fqbn": "arduino:avr:nano",
      "platform": {
        "metadata": {"id": "arduino:avr"},
        "release": {"name": "Arduino AVR Boards", "version": "1.8.6"}
      }
    },
    {
      "name": "Arduino Y\u00fan",
      "fqbn": "arduino:avr:yun",
      "platform": {
        "metadata": {"id": "arduino:avr"},
        "release": {"name": "Arduino AVR Boards", "version": "1.8.6"}
      }
    }
  ]
})json";

const char* kNewJson = R"json({
  "boards": [
    {
      "name": "Placa \"Nueva\" \\ lista",
      "fqbn": "test:avr:nueva",
      "platform": {
        "metadata": {"id": "test:avr"},
        "release": {"name": "Test Boards", "version": "1.0.0"}
      }
    }
  ]
})json";

void write_text_file(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string read_text_file(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

fs::path write_script(const fs::path& directory, const std::string& name,
                      const std::string& body) {
    const fs::path path = directory / name;
    write_text_file(path, "#!/bin/sh\n" + body);
    fs::permissions(path,
                    fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add);
    return path;
}

bool wait_until(const std::function<bool()>& predicate, int timeout_ms = 5000) {
    const auto deadline = steady_clock::now() + milliseconds(timeout_ms);
    while (steady_clock::now() < deadline) {
        if (predicate()) return true;
        std::this_thread::sleep_for(milliseconds(10));
    }
    return predicate();
}

bool contains_fqbn(const std::vector<gatu::BoardEntry>& entries, const std::string& fqbn) {
    for (const gatu::BoardEntry& entry : entries) {
        if (entry.fqbn == fqbn) return true;
    }
    return false;
}

std::string waiting_script(const fs::path& marker, const fs::path& release,
                           const std::string& json) {
    return "echo corrida >> '" + marker.string() + "'\n"
        + "i=0\n"
        + "while [ ! -f '" + release.string() + "' ] && [ $i -lt 200 ]; do\n"
        + "  sleep 0.05\n"
        + "  i=$((i + 1))\n"
        + "done\n"
        + "cat <<'JSON'\n" + json + "\nJSON\n";
}

gatu::BoardCatalogOptions catalog_options(const fs::path& script, const fs::path& directory) {
    gatu::BoardCatalogOptions options;
    options.arduino_cli = script.string();
    options.cache_dir = directory.string();
    options.ttl = hours(24);
    options.timeout_ms = 5000;
    return options;
}

} // namespace

void run_board_catalog_tests() {
    // --- Parseo del JSON real -------------------------------------------------
    {
        std::vector<gatu::BoardEntry> parsed;
        std::string error;
        CHECK(gatu::parse_board_catalog_json(kSampleJson, parsed, &error));
        CHECK(error.empty());
        CHECK(parsed.size() == 4);

        CHECK(parsed[0].name == "Arduino Uno");
        CHECK(parsed[0].fqbn == "arduino:avr:uno");
        CHECK(parsed[0].platform == "arduino:avr");
        CHECK(parsed[0].platform_name == "Arduino AVR Boards");
        CHECK(parsed[0].version == "1.8.6");
        CHECK(!parsed[0].preset);
        CHECK(parsed[3].name == "Arduino Y\xC3\xBAn");
        CHECK(parsed[3].fqbn == "arduino:avr:yun");

        // Duplicados por FQBN: se queda con el primero.
        CHECK(gatu::parse_board_catalog_json(
            R"json({"boards":[{"name":"Primera","fqbn":"test:avr:uno"},{"name":"Segunda","fqbn":"test:avr:uno"},{"name":"Sin fqbn"}]})json",
            parsed, &error));
        CHECK(parsed.size() == 1);
        CHECK(parsed[0].name == "Primera");

        // Una entrada sin nombre usa el FQBN; las que no son objeto se ignoran.
        CHECK(gatu::parse_board_catalog_json(
            R"json({"boards":[1,"texto",{"fqbn":"test:avr:sola"}]})json", parsed, &error));
        CHECK(parsed.size() == 1);
        CHECK(parsed[0].name == "test:avr:sola");

        // Lista vacia y JSON invalido.
        CHECK(gatu::parse_board_catalog_json(R"json({"boards":[]})json", parsed, &error));
        CHECK(parsed.empty());

        error.clear();
        CHECK(!gatu::parse_board_catalog_json("{ esto no es json", parsed, &error));
        CHECK(!error.empty());
        CHECK(parsed.empty());

        error.clear();
        CHECK(!gatu::parse_board_catalog_json(R"json({"otra":1})json", parsed, &error));
        CHECK(!error.empty());
    }

    // --- Presets siempre presentes -------------------------------------------
    const std::vector<gatu::BoardEntry> presets = gatu::default_board_presets();
    CHECK(presets.size() == 4);
    CHECK(presets[0].fqbn == "arduino:avr:nano:cpu=atmega328old");
    CHECK(presets[1].fqbn == "arduino:avr:nano");
    CHECK(presets[2].fqbn == "arduino:avr:uno");
    CHECK(presets[3].fqbn == "arduino:avr:mega");
    for (const gatu::BoardEntry& preset : presets) {
        CHECK(preset.preset);
        CHECK(preset.platform == "arduino:avr");
    }

    // --- Busqueda con cache fresca -------------------------------------------
    {
        const fs::path directory = make_temp_dir();
        CHECK(gatu::board_catalog_cache_path(directory.string())
              == (directory / "boards.json").string());
        write_text_file(gatu::board_catalog_cache_path(directory.string()), kSampleJson);

        gatu::BoardCatalogOptions options;
        // No debe ejecutarse: la cache esta fresca.
        options.arduino_cli = (directory / "no-existe").string();
        options.cache_dir = directory.string();
        options.ttl = hours(24);

        gatu::BoardCatalog catalog(options);
        CHECK(!catalog.loading());
        CHECK(catalog.using_cache());
        CHECK(catalog.error().empty());
        CHECK(catalog.last_updated() > system_clock::time_point{});

        const std::vector<gatu::BoardEntry> all = catalog.all();
        CHECK(all.size() == presets.size() + 2); // Uno y Nano se deduplican.
        for (std::size_t index = 0; index < presets.size(); ++index) {
            CHECK(all[index].preset);
            CHECK(all[index].fqbn == presets[index].fqbn);
        }
        CHECK(all[presets.size()].fqbn == "arduino:avr:unowifi");
        CHECK(all[presets.size() + 1].fqbn == "arduino:avr:yun");

        std::set<std::string> seen;
        for (const gatu::BoardEntry& entry : all) CHECK(seen.insert(entry.fqbn).second);

        CHECK(catalog.search("").size() == all.size());
        CHECK(catalog.search("   ").size() == all.size());

        const std::vector<gatu::BoardEntry> nano = catalog.search("NANO");
        CHECK(nano.size() == 2);
        CHECK(nano[0].fqbn == "arduino:avr:nano:cpu=atmega328old");
        CHECK(nano[1].fqbn == "arduino:avr:nano");

        const std::vector<gatu::BoardEntry> old_bootloader = catalog.search("atmega328old");
        CHECK(old_bootloader.size() == 1);
        CHECK(old_bootloader[0].preset);
        CHECK(old_bootloader[0].fqbn == "arduino:avr:nano:cpu=atmega328old");

        // El preset Uno va antes que la coincidencia parcial por nombre.
        const std::vector<gatu::BoardEntry> uno = catalog.search("uno");
        CHECK(uno.size() == 2);
        CHECK(uno[0].fqbn == "arduino:avr:uno");
        CHECK(uno[0].preset);
        CHECK(uno[1].fqbn == "arduino:avr:unowifi");
        CHECK(!uno[1].preset);

        const std::vector<gatu::BoardEntry> by_fqbn = catalog.search("ARDUINO:AVR:UNOWIFI");
        CHECK(by_fqbn.size() == 1);
        CHECK(by_fqbn[0].fqbn == "arduino:avr:unowifi");

        const std::vector<gatu::BoardEntry> mega = catalog.search("mega 2560");
        CHECK(mega.size() == 1);
        CHECK(mega[0].fqbn == "arduino:avr:mega");

        const std::vector<gatu::BoardEntry> yun = catalog.search("Y\xC3\x9AN");
        CHECK(yun.size() == 1);
        CHECK(yun[0].fqbn == "arduino:avr:yun");

        CHECK(catalog.search("zzz-no-existe").empty());

        const std::vector<gatu::BoardEntry> again = catalog.search("uno");
        CHECK(again.size() == uno.size());
        for (std::size_t index = 0; index < uno.size(); ++index) {
            CHECK(again[index].fqbn == uno[index].fqbn);
        }

        fs::remove_all(directory);
    }

    // --- Cache fresca evita el comando; refresh() lo fuerza -------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path marker = directory / "marker";
        const fs::path script = write_script(
            directory, "fake-cli",
            "echo corrida >> '" + marker.string() + "'\n"
                + "cat <<'JSON'\n" + kSampleJson + "\nJSON\n");
        write_text_file(gatu::board_catalog_cache_path(directory.string()), kSampleJson);

        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(!catalog.loading());
            CHECK(catalog.using_cache());

            std::this_thread::sleep_for(milliseconds(200));
            CHECK(!fs::exists(marker));

            catalog.refresh();
            CHECK(catalog.loading());
            CHECK(wait_until([&catalog] { return !catalog.loading(); }));
            CHECK(fs::exists(marker));
            CHECK(!catalog.using_cache());
            CHECK(catalog.error().empty());
            CHECK(contains_fqbn(catalog.all(), "arduino:avr:unowifi"));
        }

        fs::remove_all(directory);
    }

    // --- Cache caducada: se sirve mientras se refresca -----------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path marker = directory / "marker";
        const fs::path release = directory / "release";
        const fs::path cache = gatu::board_catalog_cache_path(directory.string());
        const fs::path script =
            write_script(directory, "fake-cli", waiting_script(marker, release, kNewJson));

        write_text_file(cache, kSampleJson);
        fs::last_write_time(cache, fs::file_time_type::clock::now() - hours(48));

        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(catalog.loading());
            CHECK(catalog.using_cache());

            const std::vector<gatu::BoardEntry> during = catalog.all();
            CHECK(contains_fqbn(during, "arduino:avr:unowifi"));
            CHECK(!contains_fqbn(during, "test:avr:nueva"));

            // refresh() no debe lanzar un segundo proceso mientras carga.
            catalog.refresh();
            catalog.refresh();

            write_text_file(release, "listo");
            CHECK(wait_until([&catalog] { return !catalog.loading(); }));

            CHECK(fs::exists(marker));
            CHECK(read_text_file(marker) == "corrida\n");
            CHECK(!catalog.using_cache());
            CHECK(catalog.error().empty());

            const std::vector<gatu::BoardEntry> after = catalog.all();
            CHECK(contains_fqbn(after, "test:avr:nueva"));
            CHECK(!contains_fqbn(after, "arduino:avr:unowifi"));
            CHECK(after.size() == presets.size() + 1);

            // La cache se reescribe de forma atomica y queda parseable.
            const std::string cache_text = read_text_file(cache);
            CHECK(cache_text.find("test:avr:nueva") != std::string::npos);
            CHECK(!fs::exists(cache.string() + ".tmp"));
            std::vector<gatu::BoardEntry> reparsed;
            CHECK(gatu::parse_board_catalog_json(cache_text, reparsed));
            CHECK(reparsed.size() == 1);
            // Las comillas y barras del nombre sobreviven al ida y vuelta.
            CHECK(reparsed[0].name == "Placa \"Nueva\" \\ lista");
            CHECK(reparsed[0].platform == "test:avr");
            CHECK(reparsed[0].platform_name == "Test Boards");
            CHECK(reparsed[0].version == "1.0.0");
        }

        fs::remove_all(directory);
    }

    // --- Cache corrupta: se ignora y se recarga ------------------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path marker = directory / "marker";
        const fs::path cache = gatu::board_catalog_cache_path(directory.string());
        const fs::path script = write_script(
            directory, "fake-cli",
            "echo corrida >> '" + marker.string() + "'\n"
                + "cat <<'JSON'\n" + kSampleJson + "\nJSON\n");

        write_text_file(cache, "{ esto no es json");

        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(wait_until([&catalog] { return !catalog.loading(); }));

            CHECK(fs::exists(marker));
            CHECK(!catalog.using_cache());
            CHECK(catalog.error().empty());
            CHECK(contains_fqbn(catalog.all(), "arduino:avr:unowifi"));

            std::vector<gatu::BoardEntry> reparsed;
            CHECK(gatu::parse_board_catalog_json(read_text_file(cache), reparsed));
            CHECK(reparsed.size() == 4);
        }

        fs::remove_all(directory);
    }

    // --- Carga en segundo plano con retraso ----------------------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path marker = directory / "marker";
        const fs::path release = directory / "release";
        const fs::path script =
            write_script(directory, "fake-cli", waiting_script(marker, release, kSampleJson));

        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(catalog.loading());
            CHECK(catalog.error().empty());
            CHECK(!catalog.using_cache());
            CHECK(catalog.all().size() == presets.size());

            // Refrescar mientras carga no debe duplicar el proceso.
            catalog.refresh();

            write_text_file(release, "listo");
            CHECK(wait_until([&catalog] { return !catalog.loading(); }));
            CHECK(catalog.error().empty());
            CHECK(!catalog.using_cache());
            CHECK(read_text_file(marker) == "corrida\n");
            CHECK(catalog.all().size() == presets.size() + 2);
        }

        fs::remove_all(directory);
    }

    // --- Error legible y presets intactos ------------------------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path script = write_script(
            directory, "fake-cli", "echo 'fallo simulado' >&2\nexit 3\n");

        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(wait_until([&catalog] { return !catalog.loading(); }));
            CHECK(!catalog.error().empty());
            CHECK(catalog.error().find("exit 3") != std::string::npos);
            CHECK(catalog.error().find("fallo simulado") != std::string::npos);
            CHECK(!catalog.using_cache());
            CHECK(catalog.all().size() == presets.size());
            CHECK(!fs::exists(catalog.cache_path()));
        }

        fs::remove_all(directory);
    }

    // --- El destructor cancela el proceso en curso ---------------------------
    {
        const fs::path directory = make_temp_dir();
        const fs::path marker = directory / "marker";
        const fs::path script = write_script(
            directory, "fake-cli",
            "echo corrida >> '" + marker.string() + "'\nsleep 30\n"
                + "cat <<'JSON'\n" + kSampleJson + "\nJSON\n");

        const auto started = steady_clock::now();
        {
            gatu::BoardCatalog catalog(catalog_options(script, directory));
            CHECK(catalog.loading());
            std::this_thread::sleep_for(milliseconds(150));
            CHECK(fs::exists(marker));
        }
        const auto elapsed =
            duration_cast<milliseconds>(steady_clock::now() - started).count();
        CHECK(elapsed < 3000);

        fs::remove_all(directory);
    }
}
