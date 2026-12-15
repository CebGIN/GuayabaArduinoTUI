#ifndef GUAYABA_ARDUINO_TUI_BOARDPROFILES_HPP
#define GUAYABA_ARDUINO_TUI_BOARDPROFILES_HPP

#include <string>
#include <vector>

#include "AppState.hpp"
#include "Config.hpp"

namespace gatu {

/*
    Perfil de placa guardado por el usuario: un alias corto ligado al modelo
    (FQBN) y a los identificadores estables del USB (VID/PID, serial y ruta
    by-path). El puerto /dev/ttyUSB* no se guarda como identidad: se resuelve
    en cada momento a partir de esos identificadores.
*/
struct BoardProfile {
    std::string alias;
    std::string fqbn;
    std::string board_name;
    std::string vid;
    std::string pid;
    std::string serial;
    std::string by_path;  // nombre del enlace en /dev/serial/by-path
};

enum class ProfilePortState {
    Matched,     // se identifica un unico puerto para el perfil
    Ambiguous,   // hay varios puertos compatibles y no se puede desempatar
    NotFound,    // ningun puerto conectado coincide con el perfil
};

struct ProfilePortResolution {
    ProfilePortState state = ProfilePortState::NotFound;
    std::string address;                 // solo cuando state == Matched
    std::vector<std::string> candidates; // direcciones cuando state == Ambiguous
};

// Normaliza VID/PID para comparar: minusculas y sin prefijo 0x.
std::string normalize_hardware_id(const std::string& value);

// true si el alias no es valido (vacio, demasiado largo o con caracteres
// reservados para el INI); rellena `error` con un mensaje en espanol.
bool profile_alias_error(const std::string& alias, std::string* error = nullptr);

// true si el FQBN no es valido (vacio, con espacios o sin ':').
bool profile_fqbn_error(const std::string& fqbn, std::string* error = nullptr);

// Parsea y genera el INI de perfiles. Un archivo corrupto no lanza: las lineas
// o perfiles invalidos se omiten y se describen en `warnings`.
bool parse_profiles_ini(const std::string& text,
                        std::vector<BoardProfile>& out,
                        std::vector<std::string>* warnings = nullptr);
std::string format_profiles_ini(const std::vector<BoardProfile>& profiles);

/*
    Resuelve que puerto detectado corresponde a un perfil:
      1. coincidencia fuerte por serial + VID/PID;
      2. si no, VID/PID (ignorando puertos con otro serial distinto);
      3. si hay varias, desempata por la ruta USB by-path;
      4. si sigue habiendo varias, Ambiguous con las direcciones candidatas;
      5. si no hay ninguna, NotFound.
*/
ProfilePortResolution resolve_profile_port(
    const BoardProfile& profile,
    const std::vector<DetectedPort>& ports);

// Rellena DetectedPort::by_path leyendo los enlaces de /dev/serial/by-path.
// `by_path_dir` es inyectable para pruebas headless.
void fill_usb_by_path(std::vector<DetectedPort>& ports,
                      const std::string& by_path_dir = "/dev/serial/by-path");

/*
    Coleccion persistente de perfiles en un INI propio. Los cambios se escriben
    de forma atomica (archivo temporal + rename) y solo se aplican en memoria si
    el guardado tuvo exito.
*/
class BoardProfiles {
public:
    explicit BoardProfiles(std::string path = default_profiles_path());

    const std::string& path() const { return path_; }
    const std::vector<BoardProfile>& all() const { return profiles_; }
    bool empty() const { return profiles_.empty(); }
    const BoardProfile* find(const std::string& alias) const;

    // Recarga el archivo. Si no existe, la lista queda vacia sin avisos.
    void load(std::vector<std::string>* warnings = nullptr);

    // Inserta un perfil nuevo o reemplaza el existente con el mismo alias
    // (sin distinguir mayusculas). Valida alias y FQBN.
    bool upsert(BoardProfile profile, std::string* error = nullptr);

    bool rename(const std::string& old_alias, const std::string& new_alias,
                std::string* error = nullptr);

    bool remove(const std::string& alias, std::string* error = nullptr);

private:
    bool write_candidate(const std::vector<BoardProfile>& candidate,
                         std::string* error) const;

    std::string path_;
    std::vector<BoardProfile> profiles_;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_BOARDPROFILES_HPP
