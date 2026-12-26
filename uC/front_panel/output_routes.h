/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_OUTPUT_ROUTES_H
#define OPENASC_OUTPUT_ROUTES_H
#include <stdint.h>
enum { ROUTE_ANT, ROUTE_TX_COMB, ROUTE_RX_COMB, ROUTE_RX_ANT, ROUTE_RX_BAND,
       ROUTE_BAND, ROUTE_SUBMENU1, ROUTE_SUBMENU2, ROUTE_SUBMENU3, ROUTE_SUBMENU4, ROUTE_COUNT };
/* Foreground ownership: copy the desired route, then poll bounded work.
 * Repeated changes coalesce; previously queued outputs are always cleared.
 * Empty routes explicitly release outputs. PTT must include routes_busy(). */
uint8_t output_route_set(uint8_t group,const uint8_t *route,uint8_t length);
void output_route_clear(uint8_t group);
void output_routes_poll(void);
uint8_t output_routes_busy(void);
/* Dedicated RX antenna/band changes do not inhibit transmitter PTT. */
uint8_t output_routes_critical_busy(void);
uint8_t output_route_uses(uint8_t group,uint8_t address);
#ifdef WMV_UPDATE_PROTOTYPE
/* Zero during normal operation. All boxes inhibit while this is nonzero. */
uint8_t panel_held_driver(void);
uint8_t panel_target_held(uint8_t address);
/* Return the selected contacts for just one remote receiver. A 15-byte
 * band route has at most 13 contacts. Call after both transports drain. */
uint8_t output_route_capture(uint8_t group,uint8_t address,uint8_t *command,uint8_t outputs[13]);
#endif
/* Boot-only reset of the route worker. Recover each output receiver once before
 * normal routing; discovery uses existing PINGs, not additional polling. */
void output_routes_startup(uint32_t discover_until);
void output_routes_discovered(uint8_t address);
#endif
