/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "compatibility.h"
#include <avr/pgmspace.h>

/* Embedded in both USB applications, covered by the normal image CRC.
 * The Configurator reads the selected build's requirements before HELLO. */
const struct {
    char magic[sizeof(WMV_COMPAT_MARKER)-1];
    uint8_t format;
    uint8_t revisions[WMV_COMPAT_COUNT];
} wmv_requirements PROGMEM = {
    WMV_COMPAT_MARKER, WMV_COMPAT_FORMAT, WMV_COMPAT_REVISIONS
};
