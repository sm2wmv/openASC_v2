/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_ROTATOR_COMMANDS_H
#define OPENASC_ROTATOR_COMMANDS_H
#include <stdint.h>
/* Foreground only. Stops retain their physical destination until accepted by
 * the WMV queue. Movement commands are never replayed after a full/offline bus. */
uint8_t rotator_command(uint8_t address,uint8_t sub_address,uint8_t command,uint16_t heading);
void rotator_commands_poll(void);
uint8_t rotator_stops_pending(void);
#endif
