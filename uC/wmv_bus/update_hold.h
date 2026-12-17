/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental WMV maintenance frames. Not enabled by release builds.
 */
#ifndef OPENASC_WMV_HOLD_H
#define OPENASC_WMV_HOLD_H
#include <stdint.h>
typedef struct {
    uint32_t session;
    uint8_t gateway, target;
} wmv_update_scope;
enum {
    WMV_FRAGMENT=0x92, WMV_COMMIT_PAGE, WMV_PAGE_RESULT,
    WMV_HOLD_ALL, WMV_HELD, WMV_RESTORE, WMV_REPLAYED, WMV_RELEASE_ALL,
    WMV_CANCEL_HOLD, WMV_RESTORE_DATA,
    WMV_ENTER_BOOT, WMV_BOOT_READY, WMV_BEGIN_IMAGE, WMV_FINISH_IMAGE,
    WMV_IMAGE_RESULT, WMV_RUN_IMAGE, WMV_APP_READY,
    WMV_IDENTIFY, WMV_IDENTIFIED, WMV_RELEASED
};
static inline uint8_t wmv_same_update(wmv_update_scope a,wmv_update_scope b)
{
    return a.session && a.session==b.session && a.gateway==b.gateway && a.target==b.target;
}
#endif
