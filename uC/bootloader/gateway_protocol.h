/* SPDX-License-Identifier: GPL-3.0-or-later
 * One request at a time over the setup port. Little-endian, CRC32 last.
 * OPEN: version, op, nonce32, address, profile, bytes32, imageCRC32, roster.
 * OPEN_GROUP: as OPEN with address FF and mask24 before the roster.
 * Bit 0 selects address 2 and bit 23 selects address 25.
 * DATA: version, op, session32, chunk16, 32 bytes (pad FF).
 * POLL: version, op, session32. Reply includes the request CRC at byte 16.
 */
#ifndef OPENASC_GATEWAY_PROTOCOL_H
#define OPENASC_GATEWAY_PROTOCOL_H
#include "protocol.h"
#define GW_COMMAND 0x72
#define GW_REPLY 28
#define GW_ROSTER 24
#define GW_BLOCK 32
#define GW_GROUP_TARGET 255u
#define GW_GROUP_MAGIC "OASCGP"
enum { GW_OPEN=1, GW_DATA, GW_POLL, GW_OPEN_GROUP };
enum { GW_IDLE, GW_HOLD, GW_IDENTIFY, GW_ENTER, GW_BEGIN, GW_WRITE, GW_COMMIT,
       GW_FINISH, GW_RUN, GW_RESTORE, GW_RELEASE, GW_CANCEL, GW_DONE, GW_FAILED };
enum { GW_OK, GW_INVALID, GW_OFFLINE, GW_UNSAFE, GW_ROSTER_ERROR, GW_MISSING,
       GW_WRONG_TARGET, GW_TIMEOUT, GW_FLASH_ERROR, GW_INTERRUPTED, GW_STORAGE,
       GW_CONFLICT, GW_UNKNOWN_NODE, GW_INSTALLED_MISMATCH, GW_GROUP_UNSUPPORTED };
static inline uint32_t gw_target_bit(uint8_t address)
{
    return address>=2 && address<=25 ? UINT32_C(1)<<(address-2) : 0;
}
static inline uint32_t gw_mask(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16);
}
static inline void gw_set_mask(uint8_t *p,uint32_t mask)
{
    p[0]=mask; p[1]=mask>>8; p[2]=mask>>16;
}
static inline uint8_t gw_group_valid(uint8_t profile,uint32_t mask)
{
    /* Two or more targets within one profile's DIP range. */
    uint32_t allowed=profile==FW_GENIO_SJ2W ? UINT32_C(0xffff00) :
        (profile==FW_DRIVER_V2 || profile==FW_GENIO_PA || profile==FW_GENIO_SK3W) ?
            UINT32_C(0x003fff) : 0;
    return (mask&(mask-1)) && !(mask&~allowed);
}
/* Host checks this marker after validating the complete package. B3 checks
 * the programmed application independently before committing a group image. */
static inline uint8_t gw_group_image(const uint8_t *image,uint32_t length)
{
    uint32_t i;
    uint8_t found=0;
    if(!image || length<FW_HEADER+8) return 0;
    for(i=FW_HEADER;i<=length-6;i++) {
        if(memcmp(image+i,GW_GROUP_MAGIC,6)) continue;
        if(found || i>length-8 || image[i+6]!=1 || image[i+7]!=image[5]) return 0;
        found=1;
    }
    return found;
}
static inline uint8_t gw_target_valid(uint8_t board,uint8_t address)
{
    if(board==FW_GENIO_SJ2W) return address>=10 && address<=25;
    return (board==FW_DRIVER_V2 || board==FW_GENIO_PA || board==FW_GENIO_SK3W) &&
           address>=2 && address<=15;
}
static inline uint16_t gw_chunks(uint32_t size) { return (size+255u)/256u*8u; }
static inline uint16_t gw_index(const uint8_t *p) { return p[0]|((uint16_t)p[1]<<8); }
static inline void gw_set_index(uint8_t *p,uint16_t value) { p[0]=value; p[1]=value>>8; }
#endif
