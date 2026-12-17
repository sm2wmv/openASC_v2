/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_GATEWAY_PORT_H
#define OPENASC_GATEWAY_PORT_H
#include "gateway.h"
void gateway_init(void);
uint8_t gateway_record_pending(void);
void gateway_tick(void);
uint8_t gateway_locked(void);
uint8_t gateway_receive(const wmv_message *message);
void gateway_usb(const uint8_t *request,uint8_t length,uint8_t reply[GW_REPLY]);
#endif
