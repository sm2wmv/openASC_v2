/* SPDX-License-Identifier: GPL-3.0-or-later
 * Link/traffic experiment only. Keep the real parser, echo, timer, error
 * recovery and UART ISR. The loader has one pending page result, no ordinary
 * transmit queue. In particular it must never ACK an ignored relay command.
 * Call with the same interrupt lock as the normal bus_port adapter.
 */
#include "loader_bus.h"

uint8_t loader_next_tx(wmv_bus *b, uint8_t frame[WMV_FRAME_MAX])
{
    wmv_message sync = {0, 0, 0, 0, WMV_SYNC, 1, {0}};
    uint8_t size, slot;

    b->reply_count = 0; /* Suppress all automatic ACK/NACK, including legacy requests. */
    if (!b->synchronized) b->tx_count = 0;
    if (b->transmitting || b->occupied) return 0;
    slot = b->synchronized && b->slot_active && b->address < b->device_count;
    if (b->master && b->sync_pending && (slot || b->force_sync)) {
        sync.from_addr = b->address;
        sync.data[0] = b->device_count;
        size = wmv_encode(&sync, frame);
        b->sync_pending = b->force_sync = 0;
        b->master_age = 0;
    } else if (slot && b->tx_count) {
        size = wmv_encode(&b->tx[0], frame);
        b->tx_count = 0;
    } else return 0;
    b->transmitting = 1;
    b->tx_ticks = 0;
    return size;
}

#ifdef __AVR__
#include "wmv_bus/bus_port.h"
wmv_bus bus_instance;
uint8_t bus_next_tx(uint8_t frame[WMV_FRAME_MAX])
{
#ifdef MEASURE_FULL_WMV
    return wmv_next_tx(&bus_instance, frame);
#else
    return loader_next_tx(&bus_instance, frame);
#endif
}
int main(void) { for (;;) {} } /* This is never installed. */
#endif
