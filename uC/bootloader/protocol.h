/* SPDX-License-Identifier: GPL-3.0-or-later
 * The Configurator, applications and boot sections share this wire format.
 * All multi-byte fields are little endian. Addresses are byte offsets.
 */
#ifndef OPENASC_BOOT_PROTOCOL_H
#define OPENASC_BOOT_PROTOCOL_H
#include <stdint.h>
#include <string.h>

#define FW_COMMAND 0x70
#define FW_VERSION 1
/* USB loader protocol stays at 1. Bus images and USB gateway calls require WMV2. */
#define FW_BUS_VERSION 2
#define FW_FRONT 1
#define FW_MOTHERBOARD 2
#define FW_DRIVER_V2 0x10
#define FW_GENIO_PA 0x11
#define FW_GENIO_SJ2W 0x12
#define FW_GENIO_SK3W 0x13
#define FW_PAGE 256u
#define FW_FRONT_BOOT 0x3e000UL
#define FW_MB_BOOT 0x1e000UL
#define FW_HEADER 16u
#define FW_CHUNK 32u
#define FW_REQUEST 15u
#define FW_MAX (FW_REQUEST+FW_CHUNK)
#define FW_REPLY 20u

enum { FW_HELLO=1, FW_BEGIN, FW_DATA, FW_FINISH };
enum { FW_OK, FW_BAD_IMAGE, FW_SEQUENCE, FW_WRITE_FAILED, FW_VERIFY_FAILED,
       FW_LINK_FAILED, FW_BUSY, FW_UNAVAILABLE };

static inline uint32_t fw_limit(uint8_t target)
{
#ifdef OPENASC_GENERAL_IO
    /* A General I/O image is never a valid USB image, or vice versa. */
    return target==OPENASC_GENERAL_IO ? FW_MB_BOOT-FW_PAGE : 0;
#else
    return target==FW_FRONT ? FW_FRONT_BOOT-FW_PAGE :
           target==FW_MOTHERBOARD ? FW_MB_BOOT-FW_PAGE : 0;
#endif
}
static inline uint32_t fw_get(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
           ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static inline void fw_put(uint8_t *p, uint32_t value)
{
    p[0]=value; p[1]=value>>8; p[2]=value>>16; p[3]=value>>24;
}
/* Reflected CRC-32, compatible with Python zlib.crc32. */
static inline uint32_t fw_crc_byte(uint32_t crc, uint8_t byte)
{
    uint8_t i;
    crc^=byte;
    for(i=0;i<8;i++) crc=(crc>>1)^((crc&1u) ? 0xedb88320UL : 0);
    return crc;
}
static inline uint32_t fw_crc(const uint8_t *p, uint32_t size)
{
    uint32_t crc=0xffffffffUL;
    while(size--) crc=fw_crc_byte(crc,*p++);
    return ~crc;
}
static inline uint8_t fw_prefix(const uint8_t *p)
{
    return p[0]=='O' && p[1]=='A' && p[2]=='S' && p[3]=='C' &&
           p[4]==FW_VERSION && fw_limit(p[5])!=0;
}
/* OASC, protocol, board, bus version (0 for USB), reserved zero, image size, image CRC.
 * The image checksum covers the first 12 bytes and the exact application. */
static inline uint8_t fw_header_valid(const uint8_t *p,uint8_t target)
{
#ifdef OPENASC_GENERAL_IO
    if(p[6]!=FW_BUS_VERSION) return 0;
#else
    if(p[6]) return 0;
#endif
    return fw_prefix(p) && p[5]==target && !p[7] &&
           fw_get(p+8)>=6 && !(p[8]&1) && fw_get(p+8)<=fw_limit(target);
}
/* The paired AVR builds start with an absolute JMP. Its destination is a
 * word address, including bit 16 in the opcode on the ATmega2560. */
static inline uint8_t fw_reset_valid(const uint8_t *p,uint32_t size)
{
    uint32_t entry=((uint32_t)(p[0]&1u)<<17) | ((uint32_t)p[3]<<9) | ((uint32_t)p[2]<<1);
    return (p[0]&0xfe)==0x0c && p[1]==0x94 && entry>=4 && entry<size;
}
/* Request: OASC, protocol, target, operation, offset, optional body, CRC.
 * Only DATA uses an offset. All other operations identify the image by CRC. */
static inline uint8_t fw_request_valid(const uint8_t *p,uint8_t n)
{
    return n>=FW_REQUEST && n<=FW_MAX && fw_prefix(p) &&
           fw_crc(p,n-4)==fw_get(p+n-4);
}
static inline uint8_t fw_hello(const uint8_t *p,uint8_t n)
{
    return n==FW_REQUEST && fw_request_valid(p,n) && p[6]==FW_HELLO;
}
/* Bind every response to the request, including the transmitted data. */
static inline void fw_reply(uint8_t *out,const uint8_t *p,uint8_t n,uint8_t status)
{
    memcpy(out,p,11); memcpy(out+11,p+n-4,4); out[15]=status;
    fw_put(out+16,fw_crc(out,16));
}
static inline uint8_t fw_matches(const uint8_t *out,const uint8_t *p,uint8_t n)
{
    return !memcmp(out,p,11) && !memcmp(out+11,p+n-4,4) &&
           fw_crc(out,16)==fw_get(out+16);
}
#endif
