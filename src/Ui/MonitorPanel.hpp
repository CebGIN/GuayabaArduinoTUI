#ifndef GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP

#include <cstdint>
#include <deque>
#include <functional>
#include <string>

#include <guayaba/Guayaba.hpp>

#include "SerialMonitor.hpp"

namespace gatu {

/*
    Pestana "3 Monitor": vista de lineas, estado abierto/cerrado, baudios
    (lista ampliada y personalizados), envio con fin de linea, timestamps,
    pausa y limpieza.
*/
class MonitorPanel {
public:
    struct Callbacks {
        std::function<void(const std::string&)> log_line;
        std::function<void()> refresh_status;
        std::function<std::string()> port_provider;
        std::function<void()> open_baud_picker;
    };

    MonitorPanel(int initial_baud, Callbacks callbacks);
    ~MonitorPanel();

    void build(guayaba::NodeRef<guayaba::PanelContainer>& page);
    void apply_roles();

    void start();
    void toggle();
    void stop();
    void restart_if_open();
    void drain();
    void refresh_widgets();

    void close_for_upload(bool force_monitor);
    bool finish_job(bool success);

    int current_baud() const { return baud; }
    void set_baud(int new_baud);
    bool is_open() const { return monitor.is_open(); }
    bool is_paused() const { return monitor.is_paused(); }
    std::string active_port() const;

    void focus_primary();

    guayaba::NodeRef<guayaba::Button> monitor_button_ref() const { return monitor_button; }
    guayaba::NodeRef<guayaba::Button> baud_button_ref() const { return baud_button; }

private:
    void send_from_field();
    void cycle_ending();
    void toggle_timestamps();
    void toggle_pause();
    void clear_view();
    void update_view_label();
    void show_error(const std::string& message);
    void hide_error();
    std::string ending_label() const;

    Callbacks callbacks;
    SerialMonitor monitor;
    int baud = 9600;
    LineEnding ending = LineEnding::LF;
    std::string last_monitor_error;
    bool resume_monitor_after_job = false;
    bool force_monitor_after_job = false;

    std::deque<std::string> view_lines;
    bool view_dirty = true;
    std::string last_view_text;
    std::string last_status_text;

    guayaba::NodeRef<guayaba::Label> status_label;
    guayaba::NodeRef<guayaba::Button> monitor_button;
    guayaba::NodeRef<guayaba::Button> baud_button;
    guayaba::NodeRef<guayaba::Button> timestamps_button;
    guayaba::NodeRef<guayaba::Button> pause_button;
    guayaba::NodeRef<guayaba::Button> clear_button;
    guayaba::NodeRef<guayaba::ScrollView> view_scroll;
    guayaba::NodeRef<guayaba::Label> view_label;
    guayaba::NodeRef<guayaba::LineEdit> send_edit;
    guayaba::NodeRef<guayaba::Button> ending_button;
    guayaba::NodeRef<guayaba::Button> send_button;
    guayaba::NodeRef<guayaba::Label> feedback_label;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP
