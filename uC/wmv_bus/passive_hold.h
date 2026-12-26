/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PASSIVE_HOLD_H
#define OPENASC_PASSIVE_HOLD_H
#include "protocol.h"

/* Only for participants with no actuator or boot/application handoff. */
#ifdef OPENASC_PASSIVE_HOLD
void passive_hold_init(void);
uint8_t passive_hold_available(void);
void passive_hold_receive(const wmv_message *message);
uint8_t passive_hold_active(void);
#else
static inline void passive_hold_init(void) {}
static inline void passive_hold_receive(const wmv_message *message) { (void)message; }
static inline uint8_t passive_hold_active(void) { return 0; }
#endif
#endif
