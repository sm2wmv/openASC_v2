/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BUS_MAINTENANCE_H
#define OPENASC_BUS_MAINTENANCE_H
#include <stdint.h>
/* Lightweight 1 ms ISR hook; presence updates and PINGs run in foreground. */
void bus_maintenance_init(void);
void bus_maintenance_tick(void);
/* Services the transport and returns elapsed milliseconds since the last poll.
 * SYNC timing belongs to the transport, not to the application TX queue. */
uint16_t bus_maintenance_poll(uint8_t device_type);
#endif
