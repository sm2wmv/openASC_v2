/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BUS_SCAN_H
#define OPENASC_BUS_SCAN_H
#include "../wmv_bus/discovery.h"
void scan_request(const uint8_t *p,uint8_t n,uint8_t *reply,uint32_t now,uint8_t locked);
void scan_poll(uint32_t now,uint8_t locked);
void scan_observe(const wmv_message *m);
#endif
