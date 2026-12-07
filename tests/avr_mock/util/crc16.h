#ifndef TEST_CRC16_H
#define TEST_CRC16_H
#include <stdint.h>
static inline uint16_t _crc_ccitt_update(uint16_t crc, uint8_t data)
{
    unsigned bit;
    crc ^= data;
    for (bit=0; bit<8; ++bit)
        crc = (crc & 1) ? (uint16_t)((crc >> 1)^0x8408u) : (uint16_t)(crc >> 1);
    return crc;
}
#endif
