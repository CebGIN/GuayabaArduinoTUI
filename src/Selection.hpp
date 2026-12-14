#ifndef GUAYABA_ARDUINO_TUI_SELECTION_HPP
#define GUAYABA_ARDUINO_TUI_SELECTION_HPP

#include <string>
#include <vector>

#include "AppState.hpp"

namespace gatu {

// Eleccion hecha durante la sesion actual (no se persiste en config.ini).
// Un campo vacio significa "sin elegir".
struct SessionSelection {
    std::string port;
    std::string fqbn;
};

struct PortChoice {
    std::string port;
    bool needs_picker = false;
};

struct FqbnResolution {
    std::string fqbn;
    bool needs_selection = false;
};

/*
    Decide el puerto activo:
      - config_port explicito (no vacio y distinto de "auto") gana siempre y
        no abre el picker, aunque el puerto no aparezca en `ports`;
      - si no, se reutiliza el puerto de sesion mientras siga presente;
      - en cualquier otro caso se pide el picker, incluso con una sola placa.
*/
PortChoice choose_port(const std::vector<DetectedPort>& ports,
                       const std::string& config_port,
                       const SessionSelection& session);

// Orden estable para mostrar/elegir puertos: placa reconocida (fqbn no vacio)
// > escribible > protocolo "serial" > direccion.
std::vector<DetectedPort> order_ports(std::vector<DetectedPort> ports);

/*
    Resuelve el FQBN a usar:
      - config_fqbn explicito (no vacio y distinto de "auto") tiene prioridad;
      - con "auto", se usa el FQBN de la placa detectada (puerto elegido o
        board.matching_fqbn);
      - si la placa es desconocida, se usa el FQBN recordado en la sesion o se
        pide seleccion.
*/
FqbnResolution resolve_fqbn(const DetectedPort& port,
                            const BoardInfo& board,
                            const std::string& config_fqbn,
                            const SessionSelection& session);

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_SELECTION_HPP
