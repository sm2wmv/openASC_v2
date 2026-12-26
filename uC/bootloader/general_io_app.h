/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_GENERAL_IO_APP_H
#define OPENASC_GENERAL_IO_APP_H
#include "wmv_bus/protocol.h"
/* Called in QPN idle after the state machines are initialized. */
uint8_t gi_hold_active(void);
uint8_t gi_app_poll(const wmv_message *message);
#endif
