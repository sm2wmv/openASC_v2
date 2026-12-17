/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BUS_PORT_H
#define OPENASC_BUS_PORT_H
#include "protocol.h"
extern wmv_bus bus_instance;
void bus_port_init(void);
/* Caller holds the interrupt lock. This never waits for the UART. */
void bus_port_poll(void);
/* Applies application policy before starting/retrying a frame. Caller locks. */
uint8_t bus_next_tx(uint8_t frame[WMV_FRAME_MAX]);
#endif
