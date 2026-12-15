#include "tests.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "AppState.hpp"
#include "BoardProfiles.hpp"
#include "Config.hpp"

namespace {

gatu::DetectedPort make_port(const std::string& address,
                             const std::string& vid,
                             const std::string& pid,
                             const std::string& serial = {},
                             const std::string& by_path = {}) {
    gatu::DetectedPort port;
    port.address = address;
    port.label = address;
    port.protocol = "serial";
    port.protocol_label = "Serial Port (USB)";
    port.vid = vid;
    port.pid = pid;
    port.serial = serial;
    port.by_path = by_path;
    return port;
}

gatu::BoardProfile make_profile(const std::string& alias,
                                const std::string& fqbn,
                                const std::string& vid = "1a86",
                                const std::string& pid = "7523",
                                const std::string& serial = {},
                                const std::string& by_path = {}) {
    gatu::BoardProfile profile;
    profile.alias = alias;
    profile.fqbn = fqbn;
    profile.board_name = "Arduino Nano";
    profile.vid = vid;
    profile.pid = pid;
    profile.serial = serial;
    profile.by_path = by_path;
    return profile;
}

bool contains(const std::vector<std::string>& values, const std::string& wanted) {
    return std::find(values.begin(), values.end(), wanted) != values.end();
}

} // namespace

void run_board_profiles_tests() {
    using namespace gatu;

    // Normalizacion y validaciones basicas.
    CHECK(normalize_hardware_id(" 0x1A86 ") == "1a86");
    CHECK(normalize_hardware_id("7523") == "7523");
    CHECK(profile_alias_error(""));
    CHECK(profile_alias_error("   "));
    CHECK(profile_alias_error("con \"comillas\""));
    CHECK(profile_alias_error("con [corchetes]"));
    CHECK(profile_alias_error("con = igual"));
    CHECK(profile_alias_error(std::string(41, 'a')));
    std::string alias_error;
    CHECK(!profile_alias_error("nano azul", &alias_error));
    CHECK(alias_error.empty());
    CHECK(profile_fqbn_error(""));
    CHECK(profile_fqbn_error("arduino nano"));
    CHECK(profile_fqbn_error("sin_dos_puntos"));
    CHECK(!profile_fqbn_error("arduino:avr:nano:cpu=atmega328old"));

    const fs::path directory = make_temp_dir();
    const fs::path ini_path = directory / "config" / "perfiles.ini";

    // Archivo inexistente: coleccion vacia y sin avisos.
    BoardProfiles profiles(ini_path.string());
    std::vector<std::string> warnings;
    profiles.load(&warnings);
    CHECK(profiles.empty());
    CHECK(warnings.empty());

    // Alta, persistencia y recarga con normalizacion de VID/PID.
    BoardProfile nano = make_profile("nano azul", "arduino:avr:nano:cpu=atmega328old",
                                     "0x1A86", "0x7523", "SN-NANO-1",
                                     "pci-0000:00:14.0-usb-0:2:1.0-port0");
    nano.board_name = "Arduino Nano (clon)";
    std::string error;
    CHECK(profiles.upsert(nano, &error));
    CHECK(error.empty());
    CHECK(profiles.all().size() == 1);
    CHECK(profiles.all()[0].vid == "1a86");
    CHECK(profiles.all()[0].pid == "7523");
    CHECK(fs::exists(ini_path));
    CHECK(!fs::exists(ini_path.string() + ".tmp"));

    BoardProfile esp32 = make_profile("esp32-sala", "esp32:esp32:esp32",
                                      "10c4", "ea60", "SN-ESP-9");
    esp32.board_name = "ESP32 Dev Module";
    CHECK(profiles.upsert(esp32, &error));
    CHECK(profiles.all().size() == 2);

    BoardProfiles reloaded(ini_path.string());
    reloaded.load(&warnings);
    CHECK(warnings.empty());
    CHECK(reloaded.all().size() == 2);
    const BoardProfile* loaded_nano = reloaded.find("NANO AZUL");
    CHECK(loaded_nano != nullptr);
    CHECK(loaded_nano->alias == "nano azul");
    CHECK(loaded_nano->fqbn == "arduino:avr:nano:cpu=atmega328old");
    CHECK(loaded_nano->board_name == "Arduino Nano (clon)");
    CHECK(loaded_nano->serial == "SN-NANO-1");
    CHECK(loaded_nano->by_path == "pci-0000:00:14.0-usb-0:2:1.0-port0");
    CHECK(reloaded.find("esp32-sala") != nullptr);
    CHECK(reloaded.find("no-existe") == nullptr);

    // Actualizar el mismo alias sin distinguir mayusculas reemplaza, no duplica.
    BoardProfile updated = make_profile("NANO AZUL", "arduino:avr:nano", "1a86",
                                        "7523", "SN-NANO-2");
    updated.board_name = "Nano nuevo";
    CHECK(reloaded.upsert(updated, &error));
    CHECK(reloaded.all().size() == 2);
    CHECK(reloaded.find("nano azul") != nullptr);
    CHECK(reloaded.find("nano azul")->fqbn == "arduino:avr:nano");
    CHECK(reloaded.find("nano azul")->serial == "SN-NANO-2");
    CHECK(reloaded.all()[0].fqbn == "arduino:avr:nano");

    //_validaciones no tocan el archivo ni la memoria.
    BoardProfile bad = make_profile("", "arduino:avr:nano");
    CHECK(!reloaded.upsert(bad, &error));
    CHECK(!error.empty());
    CHECK(reloaded.all().size() == 2);
    bad = make_profile("otra", "fqbn-invalido");
    CHECK(!reloaded.upsert(bad, &error));
    CHECK(reloaded.all().size() == 2);

    // Renombrar, colisiones y renombrado inexistente.
    CHECK(!reloaded.rename("nano azul", "esp32-sala", &error));
    CHECK(error.find("ya existe") != std::string::npos);
    CHECK(!reloaded.rename("fantasma", "otro", &error));
    CHECK(!error.empty());
    CHECK(!reloaded.rename("nano azul", "mal[alias]", &error));
    CHECK(reloaded.rename("NANO AZUL", "nano-taller", &error));
    CHECK(reloaded.find("nano azul") == nullptr);
    CHECK(reloaded.find("nano-taller") != nullptr);
    CHECK(reloaded.all().size() == 2);

    BoardProfiles after_rename(ini_path.string());
    after_rename.load(&warnings);
    CHECK(after_rename.all().size() == 2);
    CHECK(after_rename.find("nano-taller") != nullptr);

    // Baja.
    CHECK(!after_rename.remove("fantasma", &error));
    CHECK(after_rename.remove("ESP32-SALA", &error));
    CHECK(after_rename.all().size() == 1);
    BoardProfiles after_remove(ini_path.string());
    after_remove.load(&warnings);
    CHECK(after_remove.all().size() == 1);
    CHECK(after_remove.find("nano-taller") != nullptr);

    // INI corrupto: se omiten entradas invalidas con avisos y se conservan las buenas.
    std::vector<BoardProfile> parsed;
    std::vector<std::string> parse_warnings;
    const std::string text =
        "# comentario\n"
        "clave = fuera_de_seccion\n"
        "[perfil \"bueno\"]\n"
        "fqbn = arduino:avr:uno\n"
        "nombre = \"Arduino Uno\"\n"
        "vid = 0x2341\n"
        "pid = 0x0043\n"
        "serial = \"SN UNO\"\n"
        "desconocida = 1\n"
        "\n"
        "[perfil \"sin fqbn\"]\n"
        "nombre = Roto\n"
        "[perfil \"bueno\"]\n"
        "fqbn = arduino:avr:uno\n"
        "[perfil \"invalido\"]\n"
        "fqbn = no-valido\n"
        "[otra_cosa]\n"
        "fqbn = arduino:avr:uno\n";
    CHECK(parse_profiles_ini(text, parsed, &parse_warnings));
    CHECK(parsed.size() == 1);
    CHECK(parsed[0].alias == "bueno");
    CHECK(parsed[0].board_name == "Arduino Uno");
    CHECK(parsed[0].vid == "2341");
    CHECK(parsed[0].serial == "SN UNO");
    CHECK(parse_warnings.size() >= 5);

    // Roundtrip de formato con comillas y espacios.
    const std::string formatted = format_profiles_ini(parsed);
    std::vector<BoardProfile> reparsed;
    std::vector<std::string> reformat_warnings;
    CHECK(parse_profiles_ini(formatted, reparsed, &reformat_warnings));
    CHECK(reformat_warnings.empty());
    CHECK(reparsed.size() == 1);
    CHECK(reparsed[0].alias == "bueno");
    CHECK(reparsed[0].board_name == "Arduino Uno");
    CHECK(reparsed[0].serial == "SN UNO");

    // Resolucion de puerto por identidad: la placa se mueve de ttyUSB0 a ttyUSB1.
    BoardProfile saved = make_profile("nano", "arduino:avr:nano", "1a86", "7523", "SN-1");
    std::vector<DetectedPort> ports = {
        make_port("/dev/ttyUSB1", "1a86", "7523", "SN-1", "usb-port-1"),
        make_port("/dev/ttyUSB0", "2341", "0043", "OTRO", "usb-port-0"),
    };
    ProfilePortResolution match = resolve_profile_port(saved, ports);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB1");

    // Otro serial con el mismo VID/PID no es la misma placa.
    std::vector<DetectedPort> other_serial = {
        make_port("/dev/ttyUSB0", "1a86", "7523", "SN-2", "usb-port-0"),
    };
    match = resolve_profile_port(saved, other_serial);
    CHECK(match.state == ProfilePortState::NotFound);

    // Perfil sin serial: un unico puerto con su VID/PID se identifica.
    BoardProfile cls = make_profile("clon", "arduino:avr:nano", "1a86", "7523");
    std::vector<DetectedPort> one_match = {
        make_port("/dev/ttyUSB0", "1a86", "7523"),
        make_port("/dev/ttyUSB1", "2341", "0043"),
    };
    match = resolve_profile_port(cls, one_match);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB0");

    // Si el puerto actual no reporta serial, se acepta por VID/PID unico.
    std::vector<DetectedPort> no_serial_port = {
        make_port("/dev/ttyUSB0", "1a86", "7523"),
    };
    match = resolve_profile_port(saved, no_serial_port);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB0");

    // Dos clones identicos sin serial: desempata by_path.
    std::vector<DetectedPort> twins = {
        make_port("/dev/ttyUSB0", "1a86", "7523", {}, "usb-port-0"),
        make_port("/dev/ttyUSB1", "1a86", "7523", {}, "usb-port-1"),
    };
    BoardProfile with_path = cls;
    with_path.by_path = "usb-port-1";
    match = resolve_profile_port(with_path, twins);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB1");

    // Sin by_path ni serial: ambiguo con ambos candidatos.
    match = resolve_profile_port(cls, twins);
    CHECK(match.state == ProfilePortState::Ambiguous);
    CHECK(match.candidates.size() == 2);
    CHECK(contains(match.candidates, "/dev/ttyUSB0"));
    CHECK(contains(match.candidates, "/dev/ttyUSB1"));

    // Perfil minimo solo con by_path.
    BoardProfile only_path;
    only_path.alias = "solo-ruta";
    only_path.fqbn = "arduino:avr:nano";
    only_path.by_path = "usb-port-1";
    match = resolve_profile_port(only_path, twins);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB1");

    // Sin coincidencias.
    match = resolve_profile_port(saved, {});
    CHECK(match.state == ProfilePortState::NotFound);

    // Perfil solo con serial: no cae a VID/PID si el serial no coincide.
    BoardProfile serial_only;
    serial_only.alias = "solo-serial";
    serial_only.fqbn = "arduino:avr:nano";
    serial_only.serial = "SN-X";
    match = resolve_profile_port(serial_only, one_match);
    CHECK(match.state == ProfilePortState::NotFound);
    match = resolve_profile_port(serial_only, ports);
    CHECK(match.state == ProfilePortState::NotFound);
    std::vector<DetectedPort> serial_match = {
        make_port("/dev/ttyUSB3", "1a86", "7523", "SN-X"),
    };
    match = resolve_profile_port(serial_only, serial_match);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB3");

    // Relleno de by_path desde enlaces /dev/serial/by-path.
    const fs::path by_path_dir = directory / "by-path";
    fs::create_directories(by_path_dir);
    fs::create_symlink("../../ttyUSB0", by_path_dir / "pci-usb-0:2-port0");
    fs::create_symlink("../../ttyUSB1", by_path_dir / "pci-usb-0:3-port0");
    std::vector<DetectedPort> detected = {
        make_port("/dev/ttyUSB0", "1a86", "7523"),
        make_port("/dev/ttyUSB1", "1a86", "7523"),
    };
    fill_usb_by_path(detected, by_path_dir.string());
    CHECK(detected[0].by_path == "pci-usb-0:2-port0");
    CHECK(detected[1].by_path == "pci-usb-0:3-port0");
    BoardProfile routed = cls;
    routed.by_path = "pci-usb-0:3-port0";
    match = resolve_profile_port(routed, detected);
    CHECK(match.state == ProfilePortState::Matched);
    CHECK(match.address == "/dev/ttyUSB1");

    // Ruta por defecto bajo el directorio de configuracion.
    CHECK(default_profiles_path().find("guayaba-arduino-tui") != std::string::npos);
    CHECK(default_profiles_path().find("perfiles.ini") != std::string::npos);

    fs::remove_all(directory);
}
