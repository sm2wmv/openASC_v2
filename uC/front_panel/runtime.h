/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_FRONT_RUNTIME_H
#define OPENASC_FRONT_RUNTIME_H
#include <stdint.h>
typedef struct {
    uint8_t display_due;
    uint8_t counter_poll_buttons;
    uint8_t counter_poll_ext_devices;
    uint16_t counter_screensaver_timeout;
    uint16_t counter_ping_interval;
    uint16_t counter_ms;
    uint16_t counter_poll_radio;
    uint16_t counter_last_pulse_event;
    uint16_t counter_powermeter_update_bargraph;
    uint16_t counter_powermeter_update_text;
    uint8_t counter_critical_cmd_check;
} front_runtime_state;
extern front_runtime_state runtime;
void front_runtime_poll(void);
void front_runtime_advance(uint16_t elapsed);
#endif
