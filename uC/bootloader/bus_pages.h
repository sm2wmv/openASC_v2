/* SPDX-License-Identifier: GPL-3.0-or-later
 * WMV page transfer after a verified BEGIN.
 */
#ifndef OPENASC_LOADER_PAGES_H
#define OPENASC_LOADER_PAGES_H
#include "wmv_bus/protocol.h"
#include "wmv_bus/update_hold.h"
#include "bootloader/update.h"

enum { FRAGMENT = WMV_FRAGMENT, COMMIT_PAGE = WMV_COMMIT_PAGE, PAGE_RESULT = WMV_PAGE_RESULT };
enum { WRITTEN, MISSING, BAD_CRC, WRITE_FAILED };
enum { PIECE = 8, PIECES = FW_PAGE / PIECE };
typedef struct {
    uint8_t address, gateway, group;
    uint32_t session;
    uint16_t pages, next;
    uint32_t received, last_crc;
    uint8_t buffer[FW_PAGE];
} page_receiver;

uint8_t handle_page(page_receiver *r, const wmv_message *m, wmv_message *reply);
#endif
