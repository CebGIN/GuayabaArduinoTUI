#include "MonitorPanel.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <utility>

#include <guayaba/Guayaba.hpp>

#include "ArduinoService.hpp"
#include "UiCommon.hpp"

namespace gatu {

using namespace guayaba;

MonitorPanel::MonitorPanel(ArduinoService& service, int initial_baud, LogFn log_line,
                           NotifyFn refresh_status)
    : service(service), log_line(std::move(log_line)),
      refresh_status(std::move(refresh_status)),
      baud_index(nearest_baud_index(initial_baud)) {}

void MonitorPanel::build_widgets(NodeRef<VBox>& right_column) {
    NodeRef<HBox> monitor_row = right_column->add_child<HBox>("monitor_row", Vec2{0, 0});
    monitor_row->set_separation(2);
    monitor_row->set_content_alignment(ContentAlignment::Begin);
    monitor_row->set_anchor_left(0.0f);
    monitor_row->set_anchor_right(1.0f);
    monitor_row->set_grow_x(Grow::Both);

    NodeRef<Button> monitor_button =
        monitor_row->add_child<Button>("monitor_button", Vec2{0, 0});
    monitor_button->set_anchor_preset(AnchorPreset::TopLeft);
    monitor_button->set_text("Abrir monitor");
    ui::style_button(*monitor_button.get(), "BLUE", "BRIGHT_BLUE", "BLACK");

    NodeRef<Button> baud_button = monitor_row->add_child<Button>("baud_button", Vec2{0, 0});
    baud_button->set_anchor_preset(AnchorPreset::TopLeft);
    baud_button->set_text("Baud: 9600");
    ui::style_button(*baud_button.get(), "BLUE", "BRIGHT_BLUE", "BLACK");
}

void MonitorPanel::bind(Node& root) {
    monitor_button = root.get_node<Button>(
        "bg/main/split/right/rightbox/monitor_row/monitor_button");
    baud_button = root.get_node<Button>(
        "bg/main/split/right/rightbox/monitor_row/baud_button");
}

int MonitorPanel::baud_count() {
    return static_cast<int>(std::size(ui::SERIAL_BAUDIOS));
}

int MonitorPanel::baud_at(int index) {
    return ui::SERIAL_BAUDIOS[index];
}

int MonitorPanel::nearest_baud_index(int baud) {
    int best = 0;
    int best_distance = -1;
    for (int index = 0; index < baud_count(); ++index) {
        const int distance = std::abs(ui::SERIAL_BAUDIOS[index] - baud);
        if (best_distance < 0 || distance < best_distance) {
            best = index;
            best_distance = distance;
        }
    }
    return best;
}

int MonitorPanel::current_baud() const { return ui::SERIAL_BAUDIOS[baud_index]; }

int MonitorPanel::current_baud_index() const { return baud_index; }

void MonitorPanel::set_baud_index(int index) { baud_index = index; }

bool MonitorPanel::is_open() const { return monitor.is_open(); }

void MonitorPanel::start() {
    if (monitor.is_open()) return;

    const std::string port = service.effective_port();
    if (port.empty()) {
        log_line("[!] no hay puerto para el monitor");
        return;
    }

    std::string error;
    if (!monitor.start(port, current_baud(), &error)) {
        log_line("[!] " + error);
        last_monitor_error = monitor.last_error();
        return;
    }

    log_line("[monitor] " + port + " a " + std::to_string(current_baud())
             + " baudios (la placa se reinicia al abrir)");
}

void MonitorPanel::toggle() {
    if (monitor.is_open()) {
        monitor.stop();
        log_line("[monitor] cerrado");
    } else {
        start();
    }
}

void MonitorPanel::cycle_baud() {
    baud_index = (baud_index + 1) % baud_count();

    if (monitor.is_open()) {
        monitor.stop();
        start();
    }
    refresh_status();
}

void MonitorPanel::drain() {
    const std::deque<std::string> lines = monitor.take_lines();
    for (const std::string& line : lines) log_line("  " + line);

    if (!monitor.is_open()) {
        const std::string error = monitor.last_error();
        if (!error.empty() && error != last_monitor_error) {
            log_line("[!] monitor: " + error);
            last_monitor_error = error;
        }
    }
}

void MonitorPanel::stop() { monitor.stop(); }

void MonitorPanel::close_for_upload(bool force_monitor) {
    if (monitor.is_open()) {
        monitor.stop();
        resume_monitor_after_job = true;
        log_line("[monitor] cerrado para subir");
    } else {
        resume_monitor_after_job = false;
    }
    force_monitor_after_job = force_monitor;
}

void MonitorPanel::finish_job(bool success) {
    const bool reopen = resume_monitor_after_job || (force_monitor_after_job && success);
    if (reopen) start();
    resume_monitor_after_job = false;
    force_monitor_after_job = false;
}

void MonitorPanel::refresh_buttons() {
    if (auto* button = monitor_button.get()) {
        button->set_text(monitor.is_open() ? "Cerrar monitor" : "Abrir monitor");
    }
    if (auto* button = baud_button.get()) {
        button->set_text("Baud: " + std::to_string(current_baud()));
    }
}

} // namespace gatu
