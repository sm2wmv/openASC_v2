/* SPDX-License-Identifier: GPL-3.0-or-later
 * One foreground mailbox. Timer2 and the UART continue running while the
 * boot section writes flash. Call the foreground helpers with IRQs masked.
 */
#ifndef OPENASC_GENERAL_IO_TRANSPORT_H
#define OPENASC_GENERAL_IO_TRANSPORT_H
#include "protocol.h"
#include "wmv_bus/bus.h"

/* Only start after checking the saved address, selected scope, admission
 * and boot fuses. The driver application uses this same fixed slot count.
 * Address 1 on every other board still requires an ISP update. */
static inline uint8_t gi_transport_start(wmv_bus *b,uint8_t address,uint8_t gateway)
{
    if(!address || !gateway || address==gateway) return 0;
    if(address==1) {
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
        if(gateway>=DEF_NR_DEVICES) return 0;
        b->master=b->sync_pending=b->force_sync=1;
        b->device_count=DEF_NR_DEVICES;
#else
        return 0;
#endif
    }
    b->address=address;
    b->active_address=gateway;
    return 1;
}

static inline uint8_t gi_transport_tx(wmv_bus *b,uint8_t *frame)
{
    if(b->occupied || b->transmitting) return 0;
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
    /* SYNC takes priority without consuming the pending boot reply. The
     * only way to synchronize is through the physical RX echo. */
    if(b->master && b->sync_pending &&
       ((b->synchronized && b->slot_active) || (b->force_sync && b->idle_ticks>=5))) {
        const wmv_message sync={1,0,0,0,WMV_SYNC,1,{DEF_NR_DEVICES}};
        b->sync_pending=b->force_sync=0;
        b->master_age=0;
        b->synchronized=0;
        b->active_command=WMV_SYNC;
        b->transmitting=1;
        b->tx_ticks=0;
        return wmv_encode(&sync,frame);
    }
#endif
    if(!b->synchronized || !b->slot_active || !b->tx_count) return 0;
    b->tx_count=0; b->transmitting=1; b->tx_ticks=0;
    return wmv_encode(&b->tx[0],frame);
}

static inline uint8_t gi_transport_ready(const wmv_bus *b)
{
    return b->synchronized && b->rx_count && !b->tx_count && (!b->master || !b->transmitting);
}

/* Never truncate a SYNC at the application jump, including one that
 * started during verification or the EEPROM admission write. */
static inline uint8_t gi_transport_can_launch(const wmv_bus *b)
{
    return !b->master || (b->synchronized && !b->transmitting && !b->occupied && !b->tx_count);
}
#endif
