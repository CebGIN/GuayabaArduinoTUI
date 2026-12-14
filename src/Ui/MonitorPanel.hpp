#ifndef GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP
#define GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP

#include <functional>
#include <string>

#include <guayaba/Guayaba.hpp>

#include "SerialMonitor.hpp"

namespace gatu {

class ArduinoService;

/*
    Estado y widgets del monitor serie: abrir/cerrar, selector de baudios,
    drenado de lineas hacia el log y botones de la fila del monitor.
*/
class MonitorPanel {
public:
    using LogFn = std::function<void(const std::string&)>;
    using NotifyFn = std::function<void()>;

    MonitorPanel(ArduinoService& service, int initial_baud, LogFn log_line,
                 NotifyFn refresh_status);

    static void build_widgets(guayaba::NodeRef<guayaba::VBox>& right_column);
    void bind(guayaba::Node& root);

    void start();
    void toggle();
    void cycle_baud();
    void drain();
    void stop();

    int current_baud() const;
    int current_baud_index() const;
    void set_baud_index(int index);
    bool is_open() const;

    void close_for_upload(bool force_monitor);
    void finish_job(bool success);

    void refresh_buttons();

    static int baud_count();
    static int baud_at(int index);

    guayaba::NodeRef<guayaba::Button> monitor_button_ref() const { return monitor_button; }
    guayaba::NodeRef<guayaba::Button> baud_button_ref() const { return baud_button; }

private:
    static int nearest_baud_index(int baud);

    ArduinoService& service;
    LogFn log_line;
    NotifyFn refresh_status;
    SerialMonitor monitor;
    int baud_index = 0;
    std::string last_monitor_error;
    bool resume_monitor_after_job = false;
    bool force_monitor_after_job = false;

    guayaba::NodeRef<guayaba::Button> monitor_button;
    guayaba::NodeRef<guayaba::Button> baud_button;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_UI_MONITORPANEL_HPP
