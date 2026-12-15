#include "Selection.hpp"

#include <algorithm>
#include <utility>

namespace gatu {

namespace {

bool is_explicit(const std::string& value) {
    return !value.empty() && value != "auto";
}

} // namespace

PortChoice choose_port(const std::vector<DetectedPort>& ports,
                       const std::string& config_port,
                       const SessionSelection& session) {
    if (is_explicit(config_port)) {
        return {config_port, false};
    }

    if (!session.port.empty()) {
        for (const DetectedPort& port : ports) {
            if (port.address == session.port) {
                return {session.port, false};
            }
        }
    }

    return {{}, true};
}

std::vector<DetectedPort> order_ports(std::vector<DetectedPort> ports) {
    std::stable_sort(ports.begin(), ports.end(),
                     [](const DetectedPort& a, const DetectedPort& b) {
                         const bool a_known = !a.fqbn.empty();
                         const bool b_known = !b.fqbn.empty();
                         if (a_known != b_known) return a_known > b_known;

                         if (a.can_write != b.can_write) return a.can_write > b.can_write;

                         const bool a_serial = a.protocol == "serial";
                         const bool b_serial = b.protocol == "serial";
                         if (a_serial != b_serial) return a_serial > b_serial;

                         return a.address < b.address;
                     });
    return ports;
}

FqbnResolution resolve_fqbn(const DetectedPort& port,
                            const BoardInfo& board,
                            const std::string& config_fqbn,
                            const SessionSelection& session) {
    if (is_explicit(config_fqbn)) {
        return {config_fqbn, false};
    }

    // Una eleccion explicita del usuario en la sesion (perfil guardado,
    // catalogo o FQBN personalizado) manda sobre la placa autodetectada.
    if (!session.fqbn.empty()) {
        return {session.fqbn, false};
    }

    const std::string& detected = !port.fqbn.empty() ? port.fqbn : board.matching_fqbn;
    if (!detected.empty()) {
        return {detected, false};
    }

    return {{}, true};
}

} // namespace gatu
