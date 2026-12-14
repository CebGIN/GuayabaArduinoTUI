#ifndef GUAYABA_ARDUINO_TUI_BOARDCATALOG_HPP
#define GUAYABA_ARDUINO_TUI_BOARDCATALOG_HPP

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace gatu {

struct BoardEntry {
    std::string name;
    std::string fqbn;
    std::string platform;      // id de la plataforma, p. ej. "arduino:avr"
    std::string platform_name; // p. ej. "Arduino AVR Boards"
    std::string version;       // version de la plataforma, p. ej. "1.8.6"
    bool preset = false;
};

struct BoardCatalogOptions {
    std::string arduino_cli = "arduino-cli";

    // Vacio significa default_cache_dir().
    std::string cache_dir;

    // Cuanto tiempo se considera fresca la lista guardada en disco.
    std::chrono::seconds ttl{24 * 60 * 60};

    // Limite para `arduino-cli board listall`.
    int timeout_ms = 20000;
};

// Placas AVR que deben poder elegirse aunque arduino-cli falle o no haya cache.
std::vector<BoardEntry> default_board_presets();

// Parsea `arduino-cli board listall --format json`. Se queda con la primera
// entrada de cada FQBN, ignora las que no lo traen y deja un error en espanol
// cuando la respuesta no sirve.
bool parse_board_catalog_json(const std::string& text,
                              std::vector<BoardEntry>& out,
                              std::string* error = nullptr);

// <cache_dir>/boards.json; un cache_dir vacio usa default_cache_dir().
std::string board_catalog_cache_path(const std::string& cache_dir);

/*
    Catalogo de placas para el selector de FQBN.

    Los presets siempre estan disponibles. El constructor lee la cache de disco
    (barata) y, si falta o supera el TTL, lanza en segundo plano
    `arduino-cli board listall --format json`. Una cache fresca evita ejecutar el
    comando; una caducada se sigue sirviendo mientras se refresca.

    all()/search() devuelven copias, asi que la UI puede leerlas sin locks.
    refresh() no bloquea al llamador y nunca lanza dos cargas a la vez.
*/
class BoardCatalog {
public:
    explicit BoardCatalog(BoardCatalogOptions options = {});
    ~BoardCatalog();

    BoardCatalog(const BoardCatalog&) = delete;
    BoardCatalog& operator=(const BoardCatalog&) = delete;

    // Presets primero y, despues, el catalogo, sin duplicados por FQBN.
    std::vector<BoardEntry> all() const;
    std::vector<BoardEntry> snapshot() const { return all(); }

    // Busca por nombre, FQBN y plataforma, sin distinguir mayusculas. Todos los
    // terminos de la consulta deben aparecer. Los presets y las coincidencias
    // por nombre van antes; el resto conserva el orden estable del catalogo.
    std::vector<BoardEntry> search(const std::string& query) const;

    // Fuerza una recarga en segundo plano. No hace nada si ya hay una en curso.
    void refresh();

    bool loading() const { return loading_.load(); }
    std::string error() const;
    bool using_cache() const;
    std::chrono::system_clock::time_point last_updated() const;

    std::string cache_path() const { return board_catalog_cache_path(options_.cache_dir); }

private:
    void load_worker();
    bool load_cache(std::vector<BoardEntry>& entries, bool& fresh) const;
    void store_cache(const std::vector<BoardEntry>& entries) const;
    std::vector<BoardEntry> merged_locked() const;

    BoardCatalogOptions options_;
    std::vector<BoardEntry> presets_;
    std::vector<BoardEntry> catalog_;

    mutable std::mutex mutex_;
    std::string last_error_;
    bool using_cache_ = false;
    std::chrono::system_clock::time_point last_updated_{};

    std::atomic<bool> loading_{false};
    std::atomic<bool> cancel_{false};

    std::mutex spawn_mutex_;
    std::thread worker_;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_BOARDCATALOG_HPP
