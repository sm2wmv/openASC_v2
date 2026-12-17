/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CONFIGURATION_H
#define OPENASC_CONFIGURATION_H
#include <stdint.h>
void configuration_reset(void);
/* Apply one legacy setup write, only after complete length/index validation.
 * Returns 1 for accepted/persisted, 0 for invalid data or failed storage. */
uint8_t configuration_apply(uint8_t command, uint8_t length, const uint8_t *data);
#endif
