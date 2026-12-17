/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_RELAY_COMMANDS_H
#define OPENASC_RELAY_COMMANDS_H
#include <stdint.h>
/* Dedicated receive antennas/band outputs never carry transmitter RF. The
 * RX combinations (0x14/0x15/0x33) share the TX antenna bank and stay critical. */
static inline uint8_t relay_command_is_rx_only(uint8_t command)
{ return (command>=0x1a && command<=0x1e) || command==0x24; }
static inline uint8_t relay_command_is_critical(uint8_t command)
{
    return command>=0x10 && command<=0x33 && command!=0x1f && command!=0x20 &&
        !relay_command_is_rx_only(command);
}
#endif
