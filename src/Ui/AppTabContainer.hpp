#ifndef GUAYABA_ARDUINO_TUI_UI_APPTABCONTAINER_HPP
#define GUAYABA_ARDUINO_TUI_UI_APPTABCONTAINER_HPP

#include <string>

#include <guayaba/Guayaba.hpp>

namespace gatu {

/*
    TabContainer del motor con la barra pintada segun el tema fijo "terminal
    moderno": pestana activa invertida en cian y el resto sobre fondo oscuro.
    La interaccion (clic, flechas, visibilidad de la pestana activa) sigue en el
    TabContainer base.
*/
class AppTabContainer : public guayaba::TabContainer {
public:
    explicit AppTabContainer(const std::string& node_name = "tabs",
                             guayaba::Vec2 node_position = {0, 0});

    void on_draw(guayaba::ConsoleRenderer& renderer, const guayaba::Rect& clip) override;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_APPTABCONTAINER_HPP
