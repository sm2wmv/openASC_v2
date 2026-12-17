/* SPDX-License-Identifier: GPL-3.0-or-later
 * The CAT bridge owns the data pins in normal operation. USB1 DTR has
 * no PTT function. Use only its edges to request the existing live setup
 * transition. A single port open/close or a steady clock cannot match.
 */
#ifndef OPENASC_BOOT_WAKE_H
#define OPENASC_BOOT_WAKE_H
#include "protocol.h"
#define FW_WAKE_INTERVALS 9
#define FW_WAKE_COMMAND 0x71
#define FW_WAKE_DATA "OASC\x01"
static inline uint16_t fw_wake_ms(uint8_t index)
{
    return (0x96u & (1u<<index)) ? 440 : 160;
}
typedef struct {
    uint32_t last;
    uint8_t level,seen,edges;
} fw_wake;
static inline uint8_t fw_wake_poll(fw_wake *w,uint8_t level,uint32_t now)
{
    uint32_t elapsed;
    uint16_t expected;
    if(!w->seen) { w->level=level; w->seen=1; }
    if(level==w->level) return 0;
    w->level=level;
    elapsed=now-w->last; w->last=now;
    if(w->edges) {
        expected=fw_wake_ms(w->edges-1);
        if(elapsed<expected-80u || elapsed>expected+80u) w->edges=0;
    }
    if(++w->edges<=FW_WAKE_INTERVALS) return 0;
    w->edges=0;
    return 1;
}
#endif
