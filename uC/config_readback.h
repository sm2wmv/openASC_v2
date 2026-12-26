/* SPDX-License-Identifier: GPL-3.0-or-later
 * Setup readback v12. This is separate from the unchanged WMV bus protocol.
 * Record bytes use the versioned AVR EEPROM layout (packed, LE 16-bit words).
 * Changes to this layout require a new version, not reinterpretation of v1.
 */
#ifndef OPENASC_CONFIG_READBACK_H
#define OPENASC_CONFIG_READBACK_H
#include <stdint.h>
#include "band_plan.h"
#define CONFIG_READ_INFO 0x20
#define CONFIG_READ_RECORD 0x21
#define CONFIG_READ_VERSION 12
#define CONFIG_SIX_SEGMENT_VERSION 12
#define CONFIG_FOLLOWER_VERSION 11
#define CONFIG_SEGMENT_TUNE_VERSION 10
#define CONFIG_FIVE_SEGMENT_BAND_SIZE 105u
#define CONFIG_BAND_RECORD_SIZE 125u
#define CONFIG_SEGMENT_TUNE_RECORD_SIZE (5u+BAND_MAX)
#define CONFIG_RADIO_FEATURES_RECORD_SIZE (8u+BAND_MAX)
#define CONFIG_RADIO_POWER_MAX 200u
#define CONFIG_STATUS_SECONDS_MAX 60u
#define CONFIG_SEGMENT_SECONDS_DEFAULT 3u
#define CONFIG_CAT_OPTIONS_RECORD_SIZE 6u
/* 0 disabled, 1 IPO/off, 2 AMP1, 3 AMP2 (K3 falls back to AMP1). */
#define CONFIG_RX_PREAMP_MAX 3u
#define CONFIG_TXRX_POLICY_RECORD_SIZE 6u
#define CONFIG_TXRX_ENABLED_DEFAULT 1u
#define CONFIG_METER_SCALE_BANDS BAND_MAX
#define CONFIG_METER_SCALE_RECORD_SIZE (5u+2u*CONFIG_METER_SCALE_BANDS)
#define CONFIG_RADIO_POLICY_RECORD_SIZE 6u
#define CONFIG_RADIO_NO_POLL_TX_DEFAULT 1u
#define CONFIG_METER_HOLD_STEP_MS 100u
#define CONFIG_METER_HOLD_DEFAULT 10u
#define CONFIG_METER_BAR_SAMPLES_DEFAULT 1u
#define CONFIG_METER_BAR_SAMPLES_MAX 16u
#define CONFIG_METER_RECORD_SIZE 8u
#define CONFIG_READ_CHUNK 32
#define CONFIG_READ_REPLY_MAX (5+CONFIG_READ_CHUNK+2)
#define CONFIG_READ_FRAME_MAX (5+CONFIG_READ_REPLY_MAX)
enum {
    CONFIG_RECORD_SETTINGS=1, CONFIG_RECORD_RX, CONFIG_RECORD_RADIO,
    CONFIG_RECORD_PTT, CONFIG_RECORD_ANTENNA, CONFIG_RECORD_BAND,
    CONFIG_RECORD_ARRAY, CONFIG_RECORD_STACK, CONFIG_RECORD_METER,
    CONFIG_RECORD_RADIO_POLICY, CONFIG_RECORD_METER_SCALES, CONFIG_RECORD_TXRX_POLICY,
    CONFIG_RECORD_CAT_OPTIONS, CONFIG_RECORD_RADIO_FEATURES, CONFIG_RECORD_SEGMENT_TUNE, CONFIG_RECORD_COUNT=15
};
/* Info: version, max chunk, bands, RX slots, TX slots, record kinds, then
 * BE16 record lengths and a BE16 CRC. V1 has eight kinds; v2 adds the meter
 * record; v3 adds the radio polling policy; v4 adds per-band meter scales;
 * v5 adds the box-wide TX/RX enable policy; v6 extends to eleven bands,
 * five segments and a fifth RX band route; v7 adds MAIN RX preamp and USB CAT
 * in unused extension space without moving layout-6 records; v8 adds per-band
 * radio power and status-display durations in the same unused extension space.
 * v9 adds SK3W buttons in bit 1 of the version-2 TX/RX policy record.
 * v10 adds five optional amplifier-tune flags per band in an extension record.
 * v11 adds a box-wide same-band follower option in bit 2 of policy record v3.
 * v12 appends a sixth 20-byte segment to each band and uses bit 5 of each
 * AMP TUNE mask. EEPROM addresses and setup frame sizes are unchanged.
 * Read request: kind, index,
 * offset BE16, count. Reply echoes the request, followed by bytes and CRC.
 * CRC-16/CCITT-FALSE covers all reply payload bytes except the CRC itself.
 * Global record index=0, band index=0..bands-1, submenu index=band*4+antenna.
 */
static inline uint8_t config_segment_slots(uint8_t version)
{ return version<6 ? 2 : version<CONFIG_SIX_SEGMENT_VERSION ? 5 : BAND_SEGMENT_MAX; }
static inline uint16_t config_read_size_version(uint8_t kind,uint8_t version)
{
    switch(kind) {
    case CONFIG_RECORD_SETTINGS: return version<6 ? 120 : 112;
    case CONFIG_RECORD_RX: return version<6 ? 346 : 357;
    case CONFIG_RECORD_RADIO: return 11;
    case CONFIG_RECORD_PTT: return 27;
    case CONFIG_RECORD_ANTENNA: return 258;
    case CONFIG_RECORD_BAND: return version<6 ? 44 : version<CONFIG_SIX_SEGMENT_VERSION ?
        CONFIG_FIVE_SEGMENT_BAND_SIZE : CONFIG_BAND_RECORD_SIZE;
    case CONFIG_RECORD_ARRAY: return 123;
    case CONFIG_RECORD_STACK: return 129;
    case CONFIG_RECORD_METER: return CONFIG_METER_RECORD_SIZE;
    case CONFIG_RECORD_RADIO_POLICY: return CONFIG_RADIO_POLICY_RECORD_SIZE;
    case CONFIG_RECORD_METER_SCALES: return version<6 ? 23 : CONFIG_METER_SCALE_RECORD_SIZE;
    case CONFIG_RECORD_TXRX_POLICY: return CONFIG_TXRX_POLICY_RECORD_SIZE;
    case CONFIG_RECORD_CAT_OPTIONS: return CONFIG_CAT_OPTIONS_RECORD_SIZE;
    case CONFIG_RECORD_RADIO_FEATURES: return CONFIG_RADIO_FEATURES_RECORD_SIZE;
    case CONFIG_RECORD_SEGMENT_TUNE: return CONFIG_SEGMENT_TUNE_RECORD_SIZE;
    default: return 0;
    }
}
static inline uint16_t config_read_size(uint8_t kind)
{ return config_read_size_version(kind,CONFIG_READ_VERSION); }
static inline uint16_t config_read_crc(const uint8_t *data,uint8_t count)
{
    uint16_t crc=0xffff;
    uint8_t bit;
    while(count--) {
        crc^=(uint16_t)*data++<<8;
        for(bit=0;bit<8;++bit) crc=(crc&0x8000) ? (uint16_t)((crc<<1)^0x1021) : (uint16_t)(crc<<1);
    }
    return crc;
}
/* LE size, version, one segment mask byte per band, BE CRC. Default off. */
static inline void config_segment_tune_encode(uint8_t *data,const uint8_t *masks)
{
    uint8_t i; uint16_t crc;
    data[0]=CONFIG_SEGMENT_TUNE_RECORD_SIZE; data[1]=0; data[2]=1;
    for(i=0;i<BAND_MAX;++i) data[3+i]=masks ? masks[i] : 0;
    crc=config_read_crc(data,CONFIG_SEGMENT_TUNE_RECORD_SIZE-2);
    data[CONFIG_SEGMENT_TUNE_RECORD_SIZE-2]=crc>>8; data[CONFIG_SEGMENT_TUNE_RECORD_SIZE-1]=crc;
}
static inline uint8_t config_segment_tune_valid(const uint8_t *data)
{
    uint8_t i;
    if(data[0]!=CONFIG_SEGMENT_TUNE_RECORD_SIZE || data[1] || data[2]!=1 ||
       config_read_crc(data,CONFIG_SEGMENT_TUNE_RECORD_SIZE-2)!=
       (((uint16_t)data[CONFIG_SEGMENT_TUNE_RECORD_SIZE-2]<<8)|data[CONFIG_SEGMENT_TUNE_RECORD_SIZE-1])) return 0;
    for(i=0;i<BAND_MAX;++i) if(data[3+i]>>BAND_SEGMENT_MAX) return 0;
    return 1;
}
/* Separate extension stored after the settings record.
 * LE size, version, text hold / marker hold (100 ms units), bar samples, BE CRC.
 * Meter record v1 reserved byte 5 as zero (no averaging); v2 uses 1..16.
 * This record has its own version, independent of the overall EEPROM layout. */
static inline void config_meter_encode(uint8_t *data,uint8_t text,uint8_t marker,uint8_t samples)
{
    uint16_t crc;
    data[0]=CONFIG_METER_RECORD_SIZE; data[1]=0; data[2]=2;
    data[3]=text; data[4]=marker; data[5]=samples;
    crc=config_read_crc(data,6); data[6]=crc>>8; data[7]=crc&255;
}
static inline uint8_t config_meter_valid(const uint8_t *data)
{
    return data[0]==CONFIG_METER_RECORD_SIZE && !data[1] &&
        ((data[2]==1 && !data[5]) || (data[2]==2 && data[5]>=1 && data[5]<=CONFIG_METER_BAR_SAMPLES_MAX)) &&
        config_read_crc(data,6)==(((uint16_t)data[6]<<8)|data[7]);
}
/* Call after validating the record. Old firmware's bar used one live sample. */
static inline uint8_t config_meter_samples(const uint8_t *data)
{ return data[2]==1 ? CONFIG_METER_BAR_SAMPLES_DEFAULT : data[5]; }
/* Radio extension: LE size, version, don't poll during TX (0/1), BE CRC.
 * Invalid/absent EEPROM records default to suppressing polls during TX. */
static inline void config_radio_policy_encode(uint8_t *data,uint8_t no_poll_tx)
{
    uint16_t crc;
    data[0]=CONFIG_RADIO_POLICY_RECORD_SIZE; data[1]=0; data[2]=1; data[3]=no_poll_tx;
    crc=config_read_crc(data,4); data[4]=crc>>8; data[5]=crc&255;
}
static inline uint8_t config_radio_policy_valid(const uint8_t *data)
{
    return data[0]==CONFIG_RADIO_POLICY_RECORD_SIZE && !data[1] && data[2]==1 && data[3]<=1 &&
        config_read_crc(data,4)==(((uint16_t)data[4]<<8)|data[5]);
}
/* LE size, version, per-band LE16 forward full scales in watts, BE CRC.
 * Zero selects the meter's reported range; reflected bars keep their 3:1 scale. */
static inline void config_meter_scales_encode(uint8_t *data,const uint16_t *scales)
{
    uint8_t i;
    uint16_t crc;
    data[0]=CONFIG_METER_SCALE_RECORD_SIZE; data[1]=0; data[2]=1;
    for(i=0;i<CONFIG_METER_SCALE_BANDS;++i) {
        uint16_t value=scales ? scales[i] : 0;
        data[3+2*i]=value&255; data[4+2*i]=value>>8;
    }
    crc=config_read_crc(data,CONFIG_METER_SCALE_RECORD_SIZE-2); data[CONFIG_METER_SCALE_RECORD_SIZE-2]=crc>>8; data[CONFIG_METER_SCALE_RECORD_SIZE-1]=crc&255;
}
static inline uint8_t config_meter_scales_valid(const uint8_t *data)
{
    uint8_t size=data[0];
    return (size==23 || size==CONFIG_METER_SCALE_RECORD_SIZE) && !data[1] && data[2]==1 &&
        config_read_crc(data,size-2)==(((uint16_t)data[size-2]<<8)|data[size-1]);
}
static inline uint16_t config_meter_scale_value(const uint8_t *data,uint8_t band)
{ return band<(data[0]-5u)/2u ? (uint16_t)data[3+2*band]|((uint16_t)data[4+2*band]<<8) : 0; }
/* LE size, version, TX/RX mode enabled (0/1), BE CRC. Older boxes allowed it. */
static inline void config_txrx_policy_encode(uint8_t *data,uint8_t enabled)
{
    uint16_t crc;
    data[0]=CONFIG_TXRX_POLICY_RECORD_SIZE; data[1]=0; data[2]=1; data[3]=enabled;
    crc=config_read_crc(data,4); data[4]=crc>>8; data[5]=crc&255;
}
static inline uint8_t config_txrx_policy_valid(const uint8_t *data)
{
    return data[0]==CONFIG_TXRX_POLICY_RECORD_SIZE && !data[1] &&
        ((data[2]==1 && data[3]<=1) || (data[2]==2 && data[3]<=3) || (data[2]==3 && data[3]<=7)) &&
        config_read_crc(data,4)==(((uint16_t)data[4]<<8)|data[5]);
}
static inline void config_button_policy_encode(uint8_t *data,uint8_t txrx,uint8_t sk3w,uint8_t allow_followers)
{
    uint16_t crc;
    data[0]=CONFIG_TXRX_POLICY_RECORD_SIZE; data[1]=0; data[2]=allow_followers ? 3 : 2;
    data[3]=txrx|(sk3w<<1)|(allow_followers<<2);
    crc=config_read_crc(data,4); data[4]=crc>>8; data[5]=crc&255;
}
/* Low two bits: MAIN preamp override. Bit 2: CAT on front-panel USB instead
 * of the radio connector. Both default to zero on older EEPROMs. */
static inline void config_cat_options_encode(uint8_t *data,uint8_t mode,uint8_t usb)
{
    uint16_t crc;
    data[0]=CONFIG_CAT_OPTIONS_RECORD_SIZE; data[1]=0; data[2]=1; data[3]=mode|(usb<<2);
    crc=config_read_crc(data,4); data[4]=crc>>8; data[5]=crc&255;
}
static inline uint8_t config_cat_options_valid(const uint8_t *data)
{
    return data[0]==CONFIG_CAT_OPTIONS_RECORD_SIZE && !data[1] && data[2]==1 && data[3]<=7 &&
        config_read_crc(data,4)==(((uint16_t)data[4]<<8)|data[5]);
}
/* Layout-6 extension: LE size, version, power enabled, frequency popup seconds,
 * segment popup seconds, per-band watts (0 = leave unchanged), BE CRC. */
static inline void config_radio_features_encode(uint8_t *data,uint8_t enabled,uint8_t frequency_seconds,
    uint8_t segment_seconds,const uint8_t *watts)
{
    uint8_t i;
    uint16_t crc;
    data[0]=CONFIG_RADIO_FEATURES_RECORD_SIZE; data[1]=0; data[2]=1;
    data[3]=enabled; data[4]=frequency_seconds; data[5]=segment_seconds;
    for(i=0;i<BAND_MAX;++i) data[6+i]=watts ? watts[i] : 0;
    crc=config_read_crc(data,CONFIG_RADIO_FEATURES_RECORD_SIZE-2);
    data[CONFIG_RADIO_FEATURES_RECORD_SIZE-2]=crc>>8; data[CONFIG_RADIO_FEATURES_RECORD_SIZE-1]=crc&255;
}
static inline uint8_t config_radio_features_valid(const uint8_t *data)
{
    uint8_t i;
    if(data[0]!=CONFIG_RADIO_FEATURES_RECORD_SIZE || data[1] || data[2]!=1 || data[3]>1 ||
       data[4]>CONFIG_STATUS_SECONDS_MAX || data[5]>CONFIG_STATUS_SECONDS_MAX ||
       config_read_crc(data,CONFIG_RADIO_FEATURES_RECORD_SIZE-2)!=
       (((uint16_t)data[CONFIG_RADIO_FEATURES_RECORD_SIZE-2]<<8)|data[CONFIG_RADIO_FEATURES_RECORD_SIZE-1])) return 0;
    for(i=0;i<BAND_MAX;++i) if(data[6+i]>CONFIG_RADIO_POWER_MAX) return 0;
    return 1;
}
#endif
