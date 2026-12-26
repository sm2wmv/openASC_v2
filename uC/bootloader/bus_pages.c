/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bus_pages.h"

/* SPI/USB addresses are never accepted here. Only the next sequential page
 * of an already admitted image can be written. The final page is FF padded. */
uint8_t handle_page(page_receiver *r, const wmv_message *m, wmv_message *reply)
{
    uint16_t page;
    uint32_t detail, crc;
    uint8_t result = WRITTEN;
    if (!r->session || !r->gateway || !r->address ||
        (m->to_addr != r->address && !(r->group && !m->to_addr)) ||
        m->from_addr != r->gateway || m->flags || m->length < 6 ||
        fw_get(m->data) != r->session) return 0;
    page = m->data[4] | ((uint16_t)m->data[5] << 8);
    if (page >= r->pages || page >= FW_MB_BOOT/FW_PAGE - 1) return 0;
    if (m->cmd == FRAGMENT && m->length == 15 && page == r->next && m->data[6] < PIECES) {
        uint8_t index = m->data[6];
        memcpy(r->buffer + index * PIECE, m->data + 7, PIECE);
        r->received |= (uint32_t)1 << index;
        return 0;
    }
    if (m->cmd != COMMIT_PAGE || m->length != 14 ||
        fw_crc(m->data, 10) != fw_get(m->data + 10)) return 0;
    crc = fw_get(m->data + 6);
    if (page != r->next) {
        /* Lost response. Confirm the previous page without another erase. */
        if (page + 1 != r->next || crc != r->last_crc) return 0;
        detail = r->last_crc;
    } else if (r->received != UINT32_MAX) {
        result = MISSING;
        detail = ~r->received;
    } else if ((detail = fw_crc(r->buffer, FW_PAGE)) != crc) {
        r->received = 0;
        result = BAD_CRC;
    } else if (!flash_page((uint32_t)page * FW_PAGE, r->buffer)) {
        r->session = 0; /* Abort. Require a new BEGIN before any further writes. */
        result = WRITE_FAILED;
    } else {
        /* The flash adapter compares every byte with the buffer on readback. */
        r->received = 0;
        r->last_crc = crc;
        ++r->next;
    }
    reply->from_addr = r->address;
    reply->to_addr = r->gateway;
    reply->cmd = PAGE_RESULT;
    reply->length = 15;
    reply->flags = 0;
    memcpy(reply->data, m->data, 6);
    reply->data[6] = result;
    fw_put(reply->data + 7, detail);
    fw_put(reply->data + 11, fw_crc(reply->data, 11));
    return 1;
}
