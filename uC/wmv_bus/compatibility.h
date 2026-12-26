/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_WMV_COMPATIBILITY_H
#define OPENASC_WMV_COMPATIBILITY_H
#include "../bootloader/protocol.h"

/* A revision describes the WMV commands and semantics needed by the box.
 * Increment only affected entries for a breaking change. Zero is unknown.
 * Keep the order stable within this format. See docs/WMV_PROTOCOL.md. */
enum {
    WMV_PANEL, WMV_DRIVER, WMV_PA, WMV_SJ2W_GENIO, WMV_SK3W_GENIO,
    WMV_ROTATOR, WMV_PICKUP, WMV_FINNPA, WMV_COMPAT_COUNT
};
#define WMV_PANEL_REV       1
#define WMV_DRIVER_REV      1
#define WMV_PA_REV          1
#define WMV_SJ2W_GENIO_REV  1
#define WMV_SK3W_GENIO_REV  1
#define WMV_ROTATOR_REV     1
#define WMV_PICKUP_REV      1
#define WMV_FINNPA_REV      1
#define WMV_COMPAT_REVISIONS { WMV_PANEL_REV, WMV_DRIVER_REV, WMV_PA_REV, \
    WMV_SJ2W_GENIO_REV, WMV_SK3W_GENIO_REV, WMV_ROTATOR_REV, WMV_PICKUP_REV, WMV_FINNPA_REV }
#define WMV_COMPAT_MARKER "OASCWMV"
#define WMV_COMPAT_FORMAT 1

/* Match both PING family and hardware profile. Conventional ISP builds
 * report profile zero and have no installed-image CRC. */
static inline uint8_t wmv_compat_index(uint8_t family,uint8_t profile)
{
    if(family==1 && profile==FW_FRONT) return WMV_PANEL;
    if((family==2 || family==3) && profile==FW_DRIVER_V2) return WMV_DRIVER;
    if(family==7 && profile==FW_GENIO_PA) return WMV_PA;
    if(family==4 && profile==FW_GENIO_SJ2W) return WMV_SJ2W_GENIO;
    if(family==4 && profile==FW_GENIO_SK3W) return WMV_SK3W_GENIO;
    if(family==4 && (!profile || profile==FW_ROTATOR_SJ2W || FW_IS_SERIAL(profile))) return WMV_ROTATOR;
    if(family==6 && (!profile || FW_IS_PICKUP(profile))) return WMV_PICKUP;
    if(family==10 && !profile) return WMV_FINNPA;
    return WMV_COMPAT_COUNT;
}

static inline uint8_t wmv_compat_revision(uint8_t family,uint8_t profile)
{
    const uint8_t revisions[WMV_COMPAT_COUNT]=WMV_COMPAT_REVISIONS;
    uint8_t index=wmv_compat_index(family,profile);
    return index<WMV_COMPAT_COUNT ? revisions[index] : 0;
}
#endif
