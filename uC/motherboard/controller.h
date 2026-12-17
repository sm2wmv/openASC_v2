/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_MOTHERBOARD_CONTROLLER_H
#define OPENASC_MOTHERBOARD_CONTROLLER_H
#include <stdint.h>
#define MB_OUTPUT_COUNT 12
typedef struct { uint16_t outputs; uint8_t types[MB_OUTPUT_COUNT], aux, power; } mb_controller;
typedef enum { MB_IGNORED, MB_APPLIED, MB_INVALID, MB_READ_BCD, MB_FORWARD_PC } mb_result;
typedef struct {
    uint16_t startup, delay;
    uint8_t debounce, candidate, stable, pressed, waiting, pending;
} mb_power_button;
void mb_init(mb_controller *controller);
mb_result mb_command(mb_controller *controller, uint8_t command, uint8_t length, const uint8_t *data);
uint8_t mb_port_a(const mb_controller *controller);
uint8_t mb_bcd(uint8_t port_f);
void mb_power_tick(mb_power_button *button, uint8_t level, uint16_t elapsed);
#endif
