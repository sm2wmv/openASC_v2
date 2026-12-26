/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PASSIVE_HOLD_H
#define OPENASC_PASSIVE_HOLD_H
#include "protocol.h"

/* Only for participants with no actuator or boot/application handoff. */
#if defined(OPENASC_GENERAL_IO) && (defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2))
/* B3 pickups use the same persistent admission as other bus targets. */
#include "../bootloader/general_io_app.h"
static inline void passive_hold_init(void) { gi_app_poll(NULL); }
static inline void passive_hold_receive(const wmv_message *message) { gi_app_poll(message); }
static inline uint8_t passive_hold_active(void) { return gi_hold_active(); }
#elif defined(OPENASC_PASSIVE_HOLD)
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
