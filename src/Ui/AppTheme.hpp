#ifndef GUAYABA_ARDUINO_TUI_UI_APPTHEME_HPP
#define GUAYABA_ARDUINO_TUI_UI_APPTHEME_HPP

#include <cstdint>
#include <string>

#include <guayaba/Guayaba.hpp>

namespace gatu {
namespace ui {

/*
    Tema unico y fijo de la aplicacion: "terminal moderno".

    Paleta de 16 colores ANSI, fondo oscuro, acentos cian/verde, bordes
    redondeados discretos y seleccion invertida (cian/negro). Se construye el
    guayaba::Theme una sola vez y se aplica de forma explicita con
    apply_terminal_theme(); el motor no aplica temas automaticamente.
*/
namespace palette {
inline constexpr std::uint16_t kBackground = 0;    // BLACK
inline constexpr std::uint16_t kSurface = 0;       // BLACK
inline constexpr std::uint16_t kText = 7;          // WHITE
inline constexpr std::uint16_t kTextBright = 15;   // BRIGHT_WHITE
inline constexpr std::uint16_t kMuted = 8;         // BRIGHT_BLACK
inline constexpr std::uint16_t kAccentCyan = 14;   // BRIGHT_CYAN
inline constexpr std::uint16_t kCyan = 6;          // CYAN
inline constexpr std::uint16_t kAccentGreen = 10;  // BRIGHT_GREEN
inline constexpr std::uint16_t kGreen = 2;         // GREEN
inline constexpr std::uint16_t kWarning = 11;      // BRIGHT_YELLOW
inline constexpr std::uint16_t kError = 9;         // BRIGHT_RED
inline constexpr std::uint16_t kRed = 1;           // RED
inline constexpr std::uint16_t kBorder = 8;        // BRIGHT_BLACK
inline constexpr std::uint16_t kSelectionBackground = 14;
inline constexpr std::uint16_t kSelectionText = 0;
} // namespace palette

enum class ButtonVariant {
    Primary,  // verde: confirmar, compilar
    Accent,   // cian: acciones principales
    Danger,   // rojo: cancelar, borrar
    Neutral,  // gris: secundarias y salir
};

// Devuelve el Theme fijo (se rellena una sola vez).
guayaba::Theme& terminal_theme();

// Aplica el tema al subarbol indicado (apply_theme del motor).
void apply_terminal_theme(guayaba::Node& root);

// Ajustes de rol posteriores al tema, centralizados en la paleta.
void style_root_panel(guayaba::PanelContainer& panel);
void style_page_panel(guayaba::PanelContainer& panel);
void style_dialog_panel(guayaba::PanelContainer& panel);
void style_button(guayaba::Button& button, ButtonVariant variant = ButtonVariant::Neutral);
void style_scroll(guayaba::ScrollView& view);
void style_line_edit(guayaba::LineEdit& edit);
void style_list(guayaba::ListView& list);

} // namespace ui
} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_APPTHEME_HPP
