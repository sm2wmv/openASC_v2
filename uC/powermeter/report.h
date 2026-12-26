/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_METER_REPORT_H
#define OPENASC_METER_REPORT_H
#include <stdint.h>

/* WMV 0x70. All words are big endian. Power is in watts, VSWR in
 * hundredths. The last word is optional and used only for display. */
enum { METER_REPORT_LEGACY_SIZE=7, METER_REPORT_SIZE=9 };
typedef struct {
    uint8_t type;
    uint16_t forward, reflected, vswr, peak;
} MeterReport;

static inline uint16_t meter_report_word(const uint8_t *p)
{
    return ((uint16_t)p[0]<<8) | p[1];
}

static inline uint8_t meter_decode_report(const uint8_t *p,uint8_t length,MeterReport *r)
{
    if(length!=METER_REPORT_LEGACY_SIZE && length!=METER_REPORT_SIZE) return 0;
    r->type=p[0];
    r->forward=meter_report_word(p+1);
    r->reflected=meter_report_word(p+3);
    r->vswr=meter_report_word(p+5);
    r->peak=length==METER_REPORT_SIZE ? meter_report_word(p+7) : r->forward;
    if(r->peak<r->forward) r->peak=r->forward;
    return 1;
}
#endif
