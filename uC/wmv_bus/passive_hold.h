/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PASSIVE_HOLD_H
#define OPENASC_PASSIVE_HOLD_H
#include "protocol.h"

/* ISP-only participants share receipt handling. FinnPA additionally requires
 * the controller interlock. Never enable the passive path on an actuator. */
#if defined(OPENASC_PASSIVE_HOLD) && defined(DEVICE_TYPE_AMP_CTRL_BOARD2)
#error "FinnPA requires its actuator interlock"
#endif
#if defined(OPENASC_FINNPA_HOLD) && (!defined(DEVICE_TYPE_AMP_CTRL_BOARD2) || !defined(WMV_UPDATE_PROTOTYPE) || !defined(OPENASC_WMV_V2))
#error "FinnPA maintenance requires the WMV2 hold transport and FinnPA controller"
#endif
#if defined(OPENASC_GENERAL_IO) && (defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2))
/* B3 pickups use the same persistent admission as other bus targets. */
#include "../bootloader/general_io_app.h"
static inline void passive_hold_init(void) { gi_app_poll(NULL); }
static inline void passive_hold_receive(const wmv_message *message) { gi_app_poll(message); }
static inline uint8_t passive_hold_active(void) { return gi_hold_active(); }
#elif defined(OPENASC_PASSIVE_HOLD) || defined(OPENASC_FINNPA_HOLD)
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
