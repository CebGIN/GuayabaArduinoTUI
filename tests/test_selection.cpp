#include "tests.hpp"

#include <string>
#include <vector>

#include "ArduinoService.hpp"
#include "Selection.hpp"

namespace {

gatu::DetectedPort make_port(const std::string& address,
                             const std::string& protocol = "serial",
                             bool can_write = false,
                             const std::string& fqbn = {}) {
    gatu::DetectedPort port;
    port.address = address;
    port.label = address;
    port.protocol = protocol;
    port.protocol_label = protocol;
    port.can_write = can_write;
    port.fqbn = fqbn;
    return port;
}

} // namespace

void run_selection_tests() {
    using namespace gatu;

    // Un solo puerto tambien obliga a pasar por el picker.
    const std::vector<DetectedPort> one = {make_port("/dev/ttyUSB0", "serial", true)};
    SessionSelection session;
    PortChoice choice = choose_port(one, "auto", session);
    CHECK(choice.needs_picker);
    CHECK(choice.port.empty());

    // Con dos puertos, el picker sigue siendo obligatorio.
    const std::vector<DetectedPort> two = {
        make_port("/dev/ttyUSB0", "serial", true),
        make_port("/dev/ttyUSB1", "serial", true),
    };
    choice = choose_port(two, "auto", session);
    CHECK(choice.needs_picker);
    CHECK(choice.port.empty());

    // --port explicito evita el picker, incluso si el puerto no aparece.
    choice = choose_port(one, "/dev/ttyACM9", session);
    CHECK(!choice.needs_picker);
    CHECK(choice.port == "/dev/ttyACM9");
    choice = choose_port(two, "/dev/ttyUSB1", session);
    CHECK(!choice.needs_picker);
    CHECK(choice.port == "/dev/ttyUSB1");

    // La eleccion de sesion evita el picker mientras el puerto siga presente.
    session.port = "/dev/ttyUSB1";
    choice = choose_port(two, "auto", session);
    CHECK(!choice.needs_picker);
    CHECK(choice.port == "/dev/ttyUSB1");

    // Si el puerto de sesion desaparece (p. ej. cambia ttyUSB0 por ttyUSB1),
    // vuelve a pedir picker aunque haya otros puertos.
    const std::vector<DetectedPort> only_other = {make_port("/dev/ttyUSB0", "serial", true)};
    choice = choose_port(only_other, "auto", session);
    CHECK(choice.needs_picker);
    CHECK(choice.port.empty());

    // Orden estable: reconocida > escribible > serial > direccion.
    std::vector<DetectedPort> unordered = {
        make_port("/dev/ttyUSB1", "serial", false),
        make_port("192.168.1.10", "network", true),
        make_port("/dev/ttyACM1", "serial", true),
        make_port("/dev/ttyUSB0", "serial", false, "arduino:avr:uno"),
        make_port("/dev/ttyACM0", "serial", true),
        make_port("10.0.0.2", "network", false),
    };
    const std::vector<DetectedPort> ordered = order_ports(unordered);
    CHECK(ordered.size() == unordered.size());
    CHECK(ordered[0].address == "/dev/ttyUSB0");
    CHECK(ordered[1].address == "/dev/ttyACM0");
    CHECK(ordered[2].address == "/dev/ttyACM1");
    CHECK(ordered[3].address == "192.168.1.10");
    CHECK(ordered[4].address == "/dev/ttyUSB1");
    CHECK(ordered[5].address == "10.0.0.2");

    // Empate total: conserva el orden de entrada.
    std::vector<DetectedPort> ties = {
        make_port("/dev/ttyUSB0", "serial", true),
        make_port("/dev/ttyUSB0", "serial", true),
    };
    ties[0].label = "primero";
    ties[1].label = "segundo";
    const std::vector<DetectedPort> tied_order = order_ports(ties);
    CHECK(tied_order[0].label == "primero");
    CHECK(tied_order[1].label == "segundo");

    // resolve_fqbn: placa conocida en el puerto elegido.
    BoardInfo board;
    DetectedPort usb0 = make_port("/dev/ttyUSB0", "serial", true, "arduino:avr:uno");
    board.matching_fqbn = "arduino:avr:uno";
    SessionSelection empty_session;
    FqbnResolution resolved = resolve_fqbn(usb0, board, "auto", empty_session);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:uno");

    // Placa conocida solo en BoardInfo.matching_fqbn.
    BoardInfo board_only;
    board_only.matching_fqbn = "arduino:avr:micro";
    DetectedPort unknown = make_port("/dev/ttyUSB0", "serial", true);
    resolved = resolve_fqbn(unknown, board_only, "auto", empty_session);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:micro");

    // Placa desconocida sin eleccion de sesion: hay que preguntar.
    BoardInfo empty_board;
    resolved = resolve_fqbn(unknown, empty_board, "auto", empty_session);
    CHECK(resolved.needs_selection);
    CHECK(resolved.fqbn.empty());

    // Placa desconocida con FQBN recordado en la sesion: se reutiliza.
    SessionSelection remembered;
    remembered.fqbn = "arduino:avr:nano:cpu=atmega328old";
    resolved = resolve_fqbn(unknown, empty_board, "auto", remembered);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:nano:cpu=atmega328old");

    // Una eleccion explicita en sesion (perfil, catalogo o picker) manda sobre
    // la placa detectada.
    resolved = resolve_fqbn(usb0, board, "auto", remembered);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:nano:cpu=atmega328old");

    // FQBN explicito en config ignora la deteccion y la sesion.
    resolved = resolve_fqbn(usb0, board, "arduino:avr:nano", remembered);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:nano");
    resolved = resolve_fqbn(unknown, empty_board, "arduino:avr:nano", empty_session);
    CHECK(!resolved.needs_selection);
    CHECK(resolved.fqbn == "arduino:avr:nano");

    // Parseo puro de `arduino-cli board list --format json`: dos puertos, uno
    // CH340 sin matching_boards y otro con placa reconocida y serial.
    const std::string json = R"json({
        "detected_ports": [
            {
                "port": {
                    "address": "/dev/ttyUSB0",
                    "label": "/dev/ttyUSB0",
                    "protocol": "serial",
                    "protocol_label": "Serial Port (USB)",
                    "properties": {
                        "vid": "0x1A86",
                        "pid": "0x7523",
                        "serialNumber": "CH340-123"
                    }
                }
            },
            {
                "matching_boards": [
                    {
                        "name": "Arduino Nano",
                        "fqbn": "arduino:avr:nano:cpu=atmega328old"
                    }
                ],
                "port": {
                    "address": "/dev/ttyACM0",
                    "label": "Arduino Nano",
                    "protocol": "serial",
                    "protocol_label": "Serial Port (USB)",
                    "properties": {
                        "vid": "0x2341",
                        "pid": "0x0043",
                        "serialNumber": "NANO-456"
                    }
                }
            }
        ]
    })json";

    std::vector<DetectedPort> parsed;
    std::string parse_error;
    CHECK(parse_board_list(json, parsed, &parse_error));
    CHECK(parse_error.empty());
    CHECK(parsed.size() == 2);

    CHECK(parsed[0].address == "/dev/ttyUSB0");
    CHECK(parsed[0].label == "/dev/ttyUSB0");
    CHECK(parsed[0].protocol == "serial");
    CHECK(parsed[0].vid == "0x1A86");
    CHECK(parsed[0].pid == "0x7523");
    CHECK(parsed[0].serial == "CH340-123");
    CHECK(parsed[0].board_name.empty());
    CHECK(parsed[0].fqbn.empty());

    CHECK(parsed[1].address == "/dev/ttyACM0");
    CHECK(parsed[1].label == "Arduino Nano");
    CHECK(parsed[1].vid == "0x2341");
    CHECK(parsed[1].pid == "0x0043");
    CHECK(parsed[1].serial == "NANO-456");
    CHECK(parsed[1].board_name == "Arduino Nano");
    CHECK(parsed[1].fqbn == "arduino:avr:nano:cpu=atmega328old");

    // La placa reconocida queda primero al ordenar para el picker.
    const std::vector<DetectedPort> parsed_ordered = order_ports(parsed);
    CHECK(parsed_ordered[0].address == "/dev/ttyACM0");
    CHECK(parsed_ordered[1].address == "/dev/ttyUSB0");

    // Un puerto sin properties ni label sigue siendo valido.
    std::vector<DetectedPort> minimal;
    CHECK(parse_board_list(
        R"json({"detected_ports":[{"port":{"address":"/dev/ttyUSB9","protocol":"serial"}}]})json",
        minimal, &parse_error));
    CHECK(minimal.size() == 1);
    CHECK(minimal[0].label == "/dev/ttyUSB9");
    CHECK(minimal[0].vid.empty());
    CHECK(minimal[0].pid.empty());
    CHECK(minimal[0].serial.empty());

    // Errores de parseo.
    std::vector<DetectedPort> invalid;
    parse_error.clear();
    CHECK(!parse_board_list("{no es json", invalid, &parse_error));
    CHECK(!parse_error.empty());
    parse_error.clear();
    CHECK(!parse_board_list(R"json({"detected_ports": 3})json", invalid, &parse_error));
    CHECK(!parse_error.empty());
}
