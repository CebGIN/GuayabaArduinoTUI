#include "MonitorPanel.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

#include "AppTheme.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

MonitorPanel::MonitorPanel(int initial_baud, Callbacks callbacks)
    : callbacks(std::move(callbacks)),
      baud(std::clamp(initial_baud, ui::MIN_BAUD, ui::MAX_BAUD)) {}

MonitorPanel::~MonitorPanel() {
    monitor.stop();
}

void MonitorPanel::build(NodeRef<PanelContainer>& page) {
    NodeRef<VBox> column = page->add_child<VBox>("column", Vec2{0, 0});
    column->set_anchor_preset(AnchorPreset::FullRect);
    column->set_separation(0);
    column->set_content_alignment(ContentAlignment::Begin);

    status_label = ui::add_stretched_label(column, "status", "Monitor cerrado",
                                           ui::palette::kMuted, 1);

    NodeRef<HBox> controls = ui::add_row(column, "controls", 1);
    monitor_button = ui::add_button(controls, "monitor_button", "Abrir monitor",
                                    ui::ButtonVariant::Primary);
    baud_button = ui::add_button(controls, "baud_button",
                                 "Baud: " + std::to_string(baud), ui::ButtonVariant::Accent);
    timestamps_button = ui::add_button(controls, "timestamps_button",
                                       "Timestamps: off", ui::ButtonVariant::Neutral);
    pause_button = ui::add_button(controls, "pause_button", "Pausa",
                                  ui::ButtonVariant::Neutral);
    clear_button = ui::add_button(controls, "clear_button", "Limpiar",
                                  ui::ButtonVariant::Neutral);

    view_scroll = ui::add_scroll(column, "view");
    view_label = view_scroll->add_child<Label>("view_label", Vec2{0, 0});
    view_label->set_anchor_preset(AnchorPreset::FullRect);
    view_label->set_fit_content(true);
    view_label->set_text_color(ui::palette::kText);

    NodeRef<HBox> send_row = ui::add_row(column, "send_row", 1);
    send_edit = send_row->add_child<LineEdit>("send_edit", Vec2{0, 0});
    send_edit->set_anchor_preset(AnchorPreset::FullRect);
    send_edit->set_placeholder("Enviar texto al monitor...");
    ui::style_line_edit(*send_edit.get());
    ending_button = ui::add_button(send_row, "ending_button", "Fin: LF",
                                   ui::ButtonVariant::Neutral, true);
    send_button = ui::add_button(send_row, "send_button", "Enviar",
                                 ui::ButtonVariant::Accent, true);

    feedback_label = ui::add_stretched_label(column, "feedback", "",
                                             ui::palette::kError, 1);
    feedback_label->set_visible(false);

    if (auto* button = monitor_button.get()) {
        button->connect_signal("clicked", [this] { toggle(); });
    }
    if (auto* button = baud_button.get()) {
        button->connect_signal("clicked", [this] {
            if (callbacks.open_baud_picker) callbacks.open_baud_picker();
        });
    }
    if (auto* button = timestamps_button.get()) {
        button->connect_signal("clicked", [this] { toggle_timestamps(); });
    }
    if (auto* button = pause_button.get()) {
        button->connect_signal("clicked", [this] { toggle_pause(); });
    }
    if (auto* button = clear_button.get()) {
        button->connect_signal("clicked", [this] { clear_view(); });
    }
    if (auto* button = ending_button.get()) {
        button->connect_signal("clicked", [this] { cycle_ending(); });
    }
    if (auto* button = send_button.get()) {
        button->connect_signal("clicked", [this] { send_from_field(); });
    }
    if (auto* edit = send_edit.get()) {
        edit->connect_signal<std::string>("text_submitted",
                                          [this](const std::string&) { send_from_field(); });
    }
}

void MonitorPanel::apply_roles() {
    ui::style_button(*monitor_button.get(), ui::ButtonVariant::Primary);
    ui::style_button(*baud_button.get(), ui::ButtonVariant::Accent);
    ui::style_button(*timestamps_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*pause_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*clear_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*ending_button.get(), ui::ButtonVariant::Neutral);
    ui::style_button(*send_button.get(), ui::ButtonVariant::Accent);
    ui::style_line_edit(*send_edit.get());
    ui::style_scroll(*view_scroll.get());
    view_label->set_text_color(ui::palette::kText);
    view_label->set_background_color(ui::palette::kBackground);
    refresh_widgets();
    update_view_label();
}

std::string MonitorPanel::ending_label() const {
    switch (ending) {
        case LineEnding::None: return "None";
        case LineEnding::CR: return "CR";
        case LineEnding::LF: return "LF";
        case LineEnding::CRLF: return "CRLF";
    }
    return "LF";
}

std::string MonitorPanel::active_port() const {
    if (monitor.is_open()) return monitor.port();
    if (callbacks.port_provider) return callbacks.port_provider();
    return {};
}

void MonitorPanel::show_error(const std::string& message) {
    if (auto* label = feedback_label.get()) {
        label->set_text(ui::truncate_text(message, 74));
        label->set_text_color(ui::palette::kError);
        label->set_visible(true);
    }
}

void MonitorPanel::hide_error() {
    if (auto* label = feedback_label.get()) {
        label->set_visible(false);
    }
}

void MonitorPanel::start() {
    if (monitor.is_open()) return;

    const std::string port = callbacks.port_provider ? callbacks.port_provider() : "";
    if (port.empty()) {
        const std::string message = "No hay puerto seleccionado para el monitor";
        callbacks.log_line("[!] no hay puerto para el monitor");
        show_error(message);
        refresh_widgets();
        return;
    }

    std::string error;
    if (!monitor.start(port, baud, &error)) {
        callbacks.log_line("[!] " + error);
        last_monitor_error = monitor.last_error();
        show_error("No se pudo abrir el monitor: " + error);
        refresh_widgets();
        return;
    }

    last_monitor_error.clear();
    hide_error();
    callbacks.log_line("[monitor] " + port + " a " + std::to_string(baud)
                       + " baudios (la placa se reinicia al abrir)");
    refresh_widgets();
}

void MonitorPanel::stop() {
    const bool was_open = monitor.is_open();
    monitor.stop();
    if (was_open) refresh_widgets();
}

void MonitorPanel::toggle() {
    if (monitor.is_open()) {
        monitor.stop();
        callbacks.log_line("[monitor] cerrado");
        refresh_widgets();
    } else {
        start();
    }
}

void MonitorPanel::restart_if_open() {
    if (!monitor.is_open()) {
        refresh_widgets();
        return;
    }
    monitor.stop();
    callbacks.log_line("[monitor] reiniciando con la nueva configuracion");
    start();
}

void MonitorPanel::set_baud(int new_baud) {
    if (new_baud < ui::MIN_BAUD || new_baud > ui::MAX_BAUD) {
        callbacks.log_line("[!] baudios fuera de rango: " + std::to_string(new_baud));
        return;
    }
    if (new_baud == baud) {
        refresh_widgets();
        return;
    }
    baud = new_baud;
    callbacks.log_line("[monitor] baudios: " + std::to_string(baud));
    if (monitor.is_open()) restart_if_open();
    else refresh_widgets();
}

void MonitorPanel::toggle_timestamps() {
    const bool enabled = !monitor.timestamps_enabled();
    monitor.set_timestamps(enabled);
    callbacks.log_line(enabled ? "[monitor] timestamps activados ([HH:MM:SS.mmm])"
                               : "[monitor] timestamps desactivados");
    refresh_widgets();
}

void MonitorPanel::toggle_pause() {
    if (!monitor.is_open()) return;
    const bool paused = !monitor.is_paused();
    monitor.set_paused(paused);
    callbacks.log_line(paused ? "[monitor] pausado (las lineas se encolan)"
                              : "[monitor] reanudado");
    refresh_widgets();
}

void MonitorPanel::clear_view() {
    monitor.clear();
    view_lines.clear();
    view_dirty = true;
    hide_error();
    callbacks.log_line("[monitor] vista limpia");
    update_view_label();
    refresh_widgets();
}

void MonitorPanel::cycle_ending() {
    switch (ending) {
        case LineEnding::None: ending = LineEnding::CR; break;
        case LineEnding::CR: ending = LineEnding::LF; break;
        case LineEnding::LF: ending = LineEnding::CRLF; break;
        case LineEnding::CRLF: ending = LineEnding::None; break;
    }
    refresh_widgets();
}

void MonitorPanel::send_from_field() {
    auto* edit = send_edit.get();
    if (edit == nullptr) return;

    const std::string text = edit->get_text();
    edit->clear();
    if (text.empty() && ending == LineEnding::None) {
        hide_error();
        return;
    }

    std::string error;
    if (!monitor.send(text, ending, &error)) {
        if (error.empty()) error = "puerto no abierto";
        last_monitor_error = monitor.last_error();
        callbacks.log_line("[!] monitor: " + error);
        show_error("No se pudo enviar: " + error);
        return;
    }
    hide_error();
}

void MonitorPanel::drain() {
    const std::deque<std::string> lines = monitor.take_lines();
    bool changed = false;
    for (const std::string& line : lines) {
        view_lines.push_back(line);
        while (view_lines.size() > 1000) view_lines.pop_front();
        callbacks.log_line("  " + line);
        changed = true;
    }
    if (changed) view_dirty = true;

    if (!monitor.is_open()) {
        const std::string error = monitor.last_error();
        if (!error.empty() && error != last_monitor_error) {
            last_monitor_error = error;
            callbacks.log_line("[!] monitor: " + error);
            show_error("Monitor: " + error);
        }
    }

    if (changed) update_view_label();
    refresh_widgets();
}

void MonitorPanel::update_view_label() {
    auto* label = view_label.get();
    if (label == nullptr) return;
    view_dirty = false;

    std::string text;
    if (view_lines.empty()) {
        text = "Sin lineas recibidas.";
        label->set_text_color(ui::palette::kMuted);
    } else {
        for (const std::string& line : view_lines) {
            if (!text.empty()) text += '\n';
            text += line;
        }
        label->set_text_color(ui::palette::kText);
    }

    if (text != last_view_text) {
        last_view_text = text;
        label->set_text(text);
        if (auto* view = view_scroll.get()) view->scroll_to_bottom();
    }
}

void MonitorPanel::refresh_widgets() {
    const bool open = monitor.is_open();
    const std::string port = open
        ? monitor.port()
        : (callbacks.port_provider ? callbacks.port_provider() : std::string());
    const std::string shown_port = port.empty() ? "(sin puerto)" : port;
    const bool paused = monitor.is_paused();
    const bool timestamps = monitor.timestamps_enabled();

    std::string status;
    std::uint16_t color = ui::palette::kMuted;
    if (open) {
        status = "● ABIERTO · " + shown_port + " · "
            + std::to_string(monitor.baud()) + " bps";
        if (paused) status += " · PAUSA";
        if (timestamps) status += " · timestamps";
        color = paused ? ui::palette::kWarning : ui::palette::kAccentGreen;
    } else {
        status = "○ CERRADO · " + shown_port + " · "
            + std::to_string(baud) + " bps";
        if (timestamps) status += " · timestamps";
    }
    status = ui::truncate_text(status, 74);

    if (status != last_status_text) {
        last_status_text = status;
        if (auto* label = status_label.get()) {
            label->set_text(status);
            label->set_text_color(color);
        }
        if (callbacks.refresh_status) callbacks.refresh_status();
    } else if (auto* label = status_label.get()) {
        label->set_text_color(color);
    }

    // Button::set_text re-envuelve contra el rect cacheado; repetirlo en cada
    // refresco asegura que, tras cambiar el texto y ensanchar la celda del HBox,
    // el envoltorio quede a una sola linea y no se corte la etiqueta.
    if (auto* button = monitor_button.get()) {
        button->set_text(open ? "Cerrar monitor" : "Abrir monitor");
    }
    if (auto* button = baud_button.get()) {
        button->set_text("Baud: " + std::to_string(open ? monitor.baud() : baud));
    }
    if (auto* button = timestamps_button.get()) {
        button->set_text(timestamps ? "Timestamps: on" : "Timestamps: off");
    }
    if (auto* button = pause_button.get()) {
        button->set_text(paused ? "Reanudar" : "Pausa");
        button->set_disabled(!open);
    }
    if (auto* button = ending_button.get()) {
        button->set_text("Fin: " + ending_label());
    }
}

void MonitorPanel::close_for_upload(bool force_monitor) {
    if (monitor.is_open()) {
        monitor.stop();
        resume_monitor_after_job = true;
        callbacks.log_line("[monitor] cerrado para subir");
    } else {
        resume_monitor_after_job = false;
    }
    force_monitor_after_job = force_monitor;
    refresh_widgets();
}

bool MonitorPanel::finish_job(bool success) {
    const bool reopen = resume_monitor_after_job || (force_monitor_after_job && success);
    resume_monitor_after_job = false;
    force_monitor_after_job = false;
    if (reopen) {
        start();
        return monitor.is_open();
    }
    refresh_widgets();
    return false;
}

void MonitorPanel::focus_primary() {
    if (auto* button = monitor_button.get()) button->grab_focus();
}

} // namespace gatu
