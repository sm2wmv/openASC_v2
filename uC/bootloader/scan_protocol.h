/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SCAN_PROTOCOL_H
#define OPENASC_SCAN_PROTOCOL_H
#include "gateway_protocol.h"
/* USB request: version, op, nonce32, cursor, CRC32.
 * Reply: version, status, nonce32, local, slot count, cursor, total, flags,
 * two records, four 16-bit diagnostics, CRC32. CHECK replaces only the
 * last diagnostic with two firmware revisions, one per row (0 unknown). */
#define SCAN_COMMAND 0x73
#define SCAN_REQUEST 11
#define SCAN_REPLY 39
#define SCAN_RECORD 8
#define SCAN_OFFSET 11
#define SCAN_REVISION_OFFSET 33
#define SCAN_CAPACITY 26 /* local panel plus the 25-entry PING cache */
enum { SCAN_START=1, SCAN_READ, SCAN_START_CHECK, SCAN_READ_CHECK };
enum { SCAN_READY, SCAN_LISTENING, SCAN_OFFLINE, SCAN_HELD, SCAN_INVALID };
enum { SCAN_OVERFLOW=1, SCAN_CHANGED=2, SCAN_INCOMPLETE=4 };
/* Record: address, PING family, board profile, capabilities/status, installed CRC32. */
enum { UNIT_MASTER=1, UNIT_HOLD=2, UNIT_LOADER=4, UNIT_IMAGE=8,
       UNIT_FRESH=16, UNIT_INFO=32, UNIT_LOCAL=64, UNIT_CONFLICT=128 };
#define WMV_DISCOVER 0xa6
#define WMV_UNIT_INFO 0xa7
/* Same four-byte nonce as DISCOVER. Only this query elicits a UNIT_INFO
 * with an extra compatibility revision after the original record. */
#define WMV_QUERY_VERSION 0xa9
/* Only GROUP_PROBE replies use these bits. They are never merged into
 * the ordinary scan table, whose upper nibble has local meanings. */
#define WMV_GROUP_PROBE 0xaa
#define UNIT_GROUP_LOADER 0x10
#define UNIT_GROUP_HOLD 0x20
/* Peers predating the extra profiles reject their extended group HOLD. */
#define UNIT_GROUP_EXTENDED 0x40
#define UNIT_GROUP_MASTER 0x80 /* Driver can generate SYNC in the boot section. */
#endif
