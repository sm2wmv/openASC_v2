/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PANEL_PROTOCOL_H
#define OPENASC_PANEL_PROTOCOL_H
/* Opt-in status on either control socket. All multi-byte fields are big endian.
 * Subscribe: CONTROLLER_HELLO (legacy PANEL_SUBSCRIBE remains an alias),
 * version + four client-chosen session bytes (5 bytes).
 * Status: version, session[4], band, address, raw TX/RX masks, PTT flags,
 * band mode, flags, RX index, band context[2], segment, pickup address (16 bytes),
 * then four {kind,address,subaddress,heading[2],flags,age100ms} (7 each).
 * kind: 0 none, 1 mechanical rotator, 2 switched array.
 * age: 255 unseen, otherwise saturated at 254. Array state is local.
 * Header flags: RX enabled, separate RX, TX/RX allowed, inhibit, setup/shutdown,
 * box error. PTT bits: radio output, amplifier output, TX ACTIVE.
 */
#define PANEL_SUBSCRIBE 0xc1
#define PANEL_STATUS 0xc2
#define PANEL_VERSION 1
#define PANEL_STATUS_SIZE 44
#endif
