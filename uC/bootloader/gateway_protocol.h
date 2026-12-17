/* SPDX-License-Identifier: GPL-3.0-or-later
 * One request at a time over the setup port. Little-endian, CRC32 last.
 * OPEN: version, op, nonce32, address, profile, bytes32, imageCRC32, roster.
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
enum { GW_OPEN=1, GW_DATA, GW_POLL };
enum { GW_IDLE, GW_HOLD, GW_IDENTIFY, GW_ENTER, GW_BEGIN, GW_WRITE, GW_COMMIT,
       GW_FINISH, GW_RUN, GW_RESTORE, GW_RELEASE, GW_CANCEL, GW_DONE, GW_FAILED };
enum { GW_OK, GW_INVALID, GW_OFFLINE, GW_UNSAFE, GW_ROSTER_ERROR, GW_MISSING,
       GW_WRONG_TARGET, GW_TIMEOUT, GW_FLASH_ERROR, GW_INTERRUPTED, GW_STORAGE,
       GW_CONFLICT, GW_UNKNOWN_NODE, GW_INSTALLED_MISMATCH };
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
