/* SPDX-License-Identifier: GPL-3.0-or-later
 * Setup readback v5. This is separate from the unchanged WMV bus protocol.
 * Record bytes use the legacy AVR EEPROM layout (packed, LE 16-bit words).
 * Changes to this layout require a new version, not reinterpretation of v1.
 */
#ifndef OPENASC_CONFIG_READBACK_H
#define OPENASC_CONFIG_READBACK_H
#include <stdint.h>
#define CONFIG_READ_INFO 0x20
#define CONFIG_READ_RECORD 0x21
#define CONFIG_READ_VERSION 5
#define CONFIG_TXRX_POLICY_RECORD_SIZE 6u
#define CONFIG_TXRX_ENABLED_DEFAULT 1u
#define CONFIG_METER_SCALE_BANDS 9u
#define CONFIG_METER_SCALE_RECORD_SIZE 23u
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
    CONFIG_RECORD_RADIO_POLICY, CONFIG_RECORD_METER_SCALES, CONFIG_RECORD_TXRX_POLICY, CONFIG_RECORD_COUNT=12
};
/* Info: version, max chunk, bands, RX slots, TX slots, record kinds, then
 * BE16 record lengths and a BE16 CRC. V1 has eight kinds; v2 adds the meter
 * record; v3 adds the radio polling policy; v4 adds per-band meter scales;
 * v5 adds the box-wide TX/RX enable policy.
 * Existing records stay unchanged.
 * Read request: kind, index,
 * offset BE16, count. Reply echoes the request, followed by bytes and CRC.
 * CRC-16/CCITT-FALSE covers all reply payload bytes except the CRC itself.
 * Global record index=0, band index=0..8, submenu index=band*4+antenna.
 */
static inline uint16_t config_read_size(uint8_t kind)
{
    switch(kind) {
    case CONFIG_RECORD_SETTINGS: return 120;
    case CONFIG_RECORD_RX: return 346;
    case CONFIG_RECORD_RADIO: return 11;
    case CONFIG_RECORD_PTT: return 27;
    case CONFIG_RECORD_ANTENNA: return 258;
    case CONFIG_RECORD_BAND: return 44;
    case CONFIG_RECORD_ARRAY: return 123;
    case CONFIG_RECORD_STACK: return 129;
    case CONFIG_RECORD_METER: return CONFIG_METER_RECORD_SIZE;
    case CONFIG_RECORD_RADIO_POLICY: return CONFIG_RADIO_POLICY_RECORD_SIZE;
    case CONFIG_RECORD_METER_SCALES: return CONFIG_METER_SCALE_RECORD_SIZE;
    case CONFIG_RECORD_TXRX_POLICY: return CONFIG_TXRX_POLICY_RECORD_SIZE;
    default: return 0;
    }
}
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
/* Separate extension in the unused eight bytes after the legacy settings.
 * LE size, version, text hold / marker hold (100 ms units), bar samples, BE CRC.
 * Meter record v1 reserved byte 5 as zero (no averaging); v2 uses 1..16.
 * This record has its own version; the original eight record layouts stay fixed. */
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
/* LE size, version, nine LE16 forward full scales in watts, BE CRC.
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
    crc=config_read_crc(data,21); data[21]=crc>>8; data[22]=crc&255;
}
static inline uint8_t config_meter_scales_valid(const uint8_t *data)
{
    return data[0]==CONFIG_METER_SCALE_RECORD_SIZE && !data[1] && data[2]==1 &&
        config_read_crc(data,21)==(((uint16_t)data[21]<<8)|data[22]);
}
static inline uint16_t config_meter_scale_value(const uint8_t *data,uint8_t band)
{ return band<CONFIG_METER_SCALE_BANDS ? (uint16_t)data[3+2*band]|((uint16_t)data[4+2*band]<<8) : 0; }
/* LE size, version, TX/RX mode enabled (0/1), BE CRC. Older boxes allowed it. */
static inline void config_txrx_policy_encode(uint8_t *data,uint8_t enabled)
{
    uint16_t crc;
    data[0]=CONFIG_TXRX_POLICY_RECORD_SIZE; data[1]=0; data[2]=1; data[3]=enabled;
    crc=config_read_crc(data,4); data[4]=crc>>8; data[5]=crc&255;
}
static inline uint8_t config_txrx_policy_valid(const uint8_t *data)
{
    return data[0]==CONFIG_TXRX_POLICY_RECORD_SIZE && !data[1] && data[2]==1 && data[3]<=1 &&
        config_read_crc(data,4)==(((uint16_t)data[4]<<8)|data[5]);
}
#endif
