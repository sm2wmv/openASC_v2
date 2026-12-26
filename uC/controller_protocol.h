/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CONTROLLER_PROTOCOL_H
#define OPENASC_CONTROLLER_PROTOCOL_H
/* Identical on both TCP ports. All integers are big endian.
 * HELLO: version, session[4]. Subscribes to PANEL_STATUS and CONTROLLER_STATUS.
 * READ: version, session[4], request[2], band_context[2], item, index, option.
 * WRITE: READ header, expected_value[2], new_value[2]. No blind writes/retries.
 * REPLY: READ header, result, data[0..31]. Scalars are two bytes.
 * ACTION: version, session[4], band_context[2], legacy command, payload[0..36].
 * Stale sessions/contexts never change the box. Replies are per connection.
 */
#define CONTROLLER_VERSION 1
#define CONTROLLER_HELLO 0xd0
#define CONTROLLER_STATUS 0xd1
#define CONTROLLER_READ 0xd2
#define CONTROLLER_REPLY 0xd3
#define CONTROLLER_WRITE 0xd4
#define CONTROLLER_ACTION 0xd5
#define CONTROLLER_HEADER 12
#define CONTROLLER_STATUS_SIZE 32
/* Set this option on a CTRL_INFO read to opt this connection into a D1
 * suffix of four big-endian target bearings (A1..A4, 0..359 or 0xffff).
 * Earlier firmware ignores the option and continues sending 32 bytes. */
#define CTRL_INFO_ROTATOR_TARGETS 0x01
#define CONTROLLER_STATUS_WITH_TARGETS (CONTROLLER_STATUS_SIZE + 4*2)
enum { CTRL_OK, CTRL_INVALID, CTRL_STALE, CTRL_PTT, CTRL_BUSY, CTRL_CONFLICT, CTRL_UNSUPPORTED };
/* Scalar IDs match the physical menu's MENU_POS_* values. */
enum {
    CTRL_BAND_MODE=0, CTRL_RADIO_PTT=1, CTRL_AMP_PTT=2, CTRL_BACKLIGHT=3,
    CTRL_METER=6, CTRL_ANT_DISABLED=7, CTRL_LOCAL_MODE=10,
    CTRL_RADIO_POWER=11, CTRL_BAND_POWER=12, CTRL_RX_PREAMP=13,
    CTRL_INFO=16, CTRL_NETWORK=17, CTRL_ANTENNA=18, CTRL_SUB_NAME=19,
    CTRL_SUB_POSITION=20, CTRL_SEGMENT=21, CTRL_CLEAR_ERRORS=22
};
#endif
