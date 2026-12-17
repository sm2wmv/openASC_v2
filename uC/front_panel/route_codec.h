/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_ROUTE_CODEC_H
#define OPENASC_ROUTE_CODEC_H
#include <stdint.h>
/* Legacy EEPROM routing format: one or more output numbers, FF, address.
 * Address zero is the local twelve-output motherboard. An empty route is valid. */
uint8_t route_valid(const uint8_t *route, uint8_t length, uint8_t capacity);
typedef void (*route_sink)(uint8_t address, uint8_t length, const uint8_t *outputs, void *context);
uint8_t route_decode(const uint8_t *route, uint8_t length, uint8_t capacity, route_sink sink, void *context);
#endif
