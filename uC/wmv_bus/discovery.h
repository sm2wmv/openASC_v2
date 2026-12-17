/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_DISCOVERY_H
#define OPENASC_DISCOVERY_H
#include "protocol.h"
#include "../bootloader/scan_protocol.h"
void wmv_identity(uint8_t row[SCAN_RECORD]);
uint8_t wmv_discovery_reply(const wmv_message *message);
#endif
