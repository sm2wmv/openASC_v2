/* SPDX-License-Identifier: GPL-3.0-or-later
 * Setup readback v1. This is separate from the unchanged WMV bus protocol.
 * Record bytes use the legacy AVR EEPROM layout (packed, LE 16-bit words).
 * Changes to this layout require a new version, not reinterpretation of v1.
 */
#ifndef OPENASC_CONFIG_READBACK_H
#define OPENASC_CONFIG_READBACK_H
#include <stdint.h>
#define CONFIG_READ_INFO 0x20
#define CONFIG_READ_RECORD 0x21
#define CONFIG_READ_VERSION 1
#define CONFIG_READ_CHUNK 32
#define CONFIG_READ_REPLY_MAX (5+CONFIG_READ_CHUNK+2)
#define CONFIG_READ_FRAME_MAX (5+CONFIG_READ_REPLY_MAX)
enum {
    CONFIG_RECORD_SETTINGS=1, CONFIG_RECORD_RX, CONFIG_RECORD_RADIO,
    CONFIG_RECORD_PTT, CONFIG_RECORD_ANTENNA, CONFIG_RECORD_BAND,
    CONFIG_RECORD_ARRAY, CONFIG_RECORD_STACK, CONFIG_RECORD_COUNT=8
};
/* Info: version, max chunk, bands, RX slots, TX slots, record kinds, then
 * eight BE16 record lengths and a BE16 CRC. Read request: kind, index,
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
#endif
