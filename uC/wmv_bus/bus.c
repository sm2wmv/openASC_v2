/* SPDX-License-Identifier: GPL-3.0-or-later
 * Legacy API over the independent transport. Always restore interrupt state.
 */
#include "bus.h"
#include "bus_port.h"
#include "bus_ping.h"
#ifdef OPENASC_WMV_V2
#include "discovery.h"
#endif
#include <string.h>
#include "../atomic.h"
wmv_bus bus_instance;
static uint8_t configured_address;
static volatile uint8_t critical_failure;

void __attribute__((weak)) bus_application_tx_changed(void) {}
void __attribute__((weak)) bus_application_faults(uint8_t faults) { (void)faults; }
uint8_t __attribute__((weak)) bus_application_tx_permitted(const BUS_MESSAGE *message)
{ (void)message; return 1; }
static void reset_transport(uint8_t master,uint8_t count)
{
#ifdef WMV_UPDATE_PROTOTYPE
    wmv_update_scope hold=bus_instance.hold;
#endif
    wmv_init(&bus_instance,configured_address,master,count);
#ifdef WMV_UPDATE_PROTOTYPE
    bus_instance.hold=hold;
#endif
#if defined(DEVICE_TYPE_DRIVER_UNIT_V2)
    bus_instance.defer_critical_ack=1;
#endif
}
void bus_init(void)
{
    OPENASC_ATOMIC {
        reset_transport(0,0);
        critical_failure = 0;
        bus_port_init();
    }
    bus_ping_init();
}
void bus_set_address(uint8_t address)
{
    OPENASC_ATOMIC {
        if (bus_instance.transmitting) return;
        configured_address = address;
        reset_transport(bus_instance.master,bus_instance.device_count);
    }
}
uint8_t bus_get_address(void) { return configured_address; }
void bus_set_is_master(uint8_t master, uint8_t count)
{
    OPENASC_ATOMIC {
        if (!bus_instance.transmitting)
            reset_transport(master,count);
    }
}
uint8_t bus_is_master(void) { return bus_instance.master; }
void bus_set_device_count(uint8_t count)
{
    OPENASC_ATOMIC {
        if (!bus_instance.transmitting && count > configured_address) {
            bus_instance.device_count = count;
            if (bus_instance.master) bus_instance.sync_pending = 1;
        }
    }
}
uint8_t bus_get_device_count(void) { return bus_instance.device_count; }
uint8_t bus_allowed_to_send(void)
{
    uint8_t result;
    OPENASC_ATOMIC {
        result = bus_instance.synchronized && configured_address < bus_instance.device_count;
    }
    return result;
}
uint8_t bus_tx_available(void)
{
    uint8_t available;
    OPENASC_ATOMIC { available=BUS_TX_QUEUE_SIZE-bus_instance.tx_count; }
    return available;
}
uint8_t bus_tx_idle(void)
{
    uint8_t idle;
    OPENASC_ATOMIC { idle=!bus_instance.tx_count && !bus_instance.transmitting && !bus_instance.reply_count; }
    return idle;
}
static uint8_t make_message(BUS_MESSAGE *m, uint8_t from, uint8_t to,
    uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data)
{
    if (!from || length > BUS_MESSAGE_DATA_SIZE || (length && !data)) return 0;
    memset(m, 0, sizeof *m);
    m->from_addr = from; m->to_addr = to; m->flags = flags;
    m->cmd = command; m->length = length;
    if (length) memcpy(m->data, data, length);
    return 1;
}
bus_result bus_add_tx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data)
{
    return bus_add_tx_message_tracked(from,to,flags,command,length,data,NULL);
}
bus_result bus_add_tx_message_tracked(uint8_t from,uint8_t to,uint8_t flags,uint8_t command,
                                      uint8_t length,const uint8_t *data,uint8_t *sequence)
{
    BUS_MESSAGE message;
    bus_result result = WMV_INVALID;
    if(sequence) *sequence=0;
    if (make_message(&message, from, to, flags, command, length, data)) {
#ifdef WMV_TRANSACTIONS
        if(to && (flags&WMV_ACK_REQUEST)) {
            OPENASC_ATOMIC { message.flags=wmv_next_flags(&bus_instance,to); }
        }
#endif
        wmv_prepare(&message);
        OPENASC_ATOMIC {
            result = bus_application_tx_permitted(&message) ?
                wmv_submit(&bus_instance,&message) : WMV_BLOCKED;
        }
#ifdef WMV_TRANSACTIONS
        if(result==WMV_OK && sequence && (message.flags&WMV_ACK_REQUEST))
            *sequence=message.flags&WMV_SEQUENCE_MASK;
#endif
    }
    if (result != WMV_OK && wmv_is_critical(command)) {
        OPENASC_ATOMIC {
            uint8_t reason=result==WMV_FULL ? WMV_FAILURE_FULL :
                (result==WMV_UNSYNCHRONIZED ? WMV_FAILURE_UNSYNCHRONIZED : WMV_FAILURE_INVALID);
            wmv_record_failure(&bus_instance,reason,to,command,0);
            critical_failure = 1;
        }
    }
    bus_application_tx_changed();
    return result;
}
#ifdef WMV_TRANSACTIONS
uint8_t bus_tx_request_unsent(uint8_t address,uint8_t sequence)
{
    uint8_t unsent=0;
    OPENASC_ATOMIC {
        uint8_t index=bus_instance.tx_head,count=bus_instance.tx_count;
        while(count--) {
            const BUS_MESSAGE *m=&bus_instance.tx[index];
            if(m->to_addr==address && m->flags==(sequence|WMV_ACK_REQUEST)) {
                /* An application reply can arrive even if the request ACK
                 * was lost. OPEN alone never counts as sending the request. */
                unsent=index!=bus_instance.tx_head || !bus_instance.waiting_ack || bus_instance.opening;
                break;
            }
            if(++index==BUS_TX_QUEUE_SIZE) index=0;
        }
    }
    return unsent;
}
#endif
uint8_t bus_next_tx(uint8_t frame[WMV_FRAME_MAX])
{
    /* A status change may invalidate work already queued or awaiting its ACK.
     * Finish bytes already on the wire, then cancel before another attempt. */
    while(!bus_instance.transmitting && bus_instance.tx_count) {
        const BUS_MESSAGE *message=&bus_instance.tx[bus_instance.tx_head];
        if(bus_application_tx_permitted(message)) break;
        if(wmv_is_critical(message->cmd)) {
            critical_failure=1;
            wmv_record_failure(&bus_instance,WMV_FAILURE_INVALID,
                message->to_addr,message->cmd,bus_instance.attempts);
        }
        wmv_cancel_tx_head(&bus_instance);
    }
    return wmv_next_tx(&bus_instance,frame);
}
bus_result bus_add_rx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data)
{
    BUS_MESSAGE message;
    bus_result result = WMV_FULL;
    if (!make_message(&message, from, to, flags, command, length, data)) return WMV_INVALID;
    message.checksum=wmv_checksum(&message);
    OPENASC_ATOMIC {
#ifdef WMV_UPDATE_PROTOTYPE
        if(!wmv_hold_permitted(&bus_instance,&message)) return WMV_BLOCKED;
#endif
        if (bus_instance.rx_count < BUS_RX_QUEUE_SIZE) {
            uint8_t index = (uint8_t)((bus_instance.rx_head + bus_instance.rx_count) % BUS_RX_QUEUE_SIZE);
            bus_instance.rx[index] = message;
#ifdef WMV_TRANSACTIONS
            bus_instance.rx_ttl[index]=0;
#endif
            ++bus_instance.rx_count; result = WMV_OK;
        }
    }
    return result;
}
uint8_t bus_check_rx_status(BUS_MESSAGE *message)
{
    uint8_t result;
    OPENASC_ATOMIC { result = wmv_receive(&bus_instance, message); }
#ifdef OPENASC_WMV_V2
    if(result && wmv_discovery_reply(message)) return 0;
#endif
    return result;
}
uint8_t bus_peek_rx_message(BUS_MESSAGE *message)
{
    uint8_t result;
    OPENASC_ATOMIC { result=wmv_peek(&bus_instance,message); }
    return result;
}
uint8_t bus_consume_rx_message(const BUS_MESSAGE *message)
{
    uint8_t result;
    OPENASC_ATOMIC { result=wmv_consume(&bus_instance,message); }
#ifdef OPENASC_WMV_V2
    if(result && wmv_discovery_reply(message)) return 0;
#endif
    return result;
}
void bus_check_tx_status(void)
{
    uint8_t faults;
    OPENASC_ATOMIC {
        bus_port_poll();
        faults = bus_instance.faults; bus_instance.faults = 0;
    }
    if (critical_failure || bus_instance.critical_failed) faults |= WMV_FAULT_DELIVERY;
    if (faults) bus_application_faults(faults);
}
void bus_check_ack_list(void)
{
    OPENASC_ATOMIC { bus_port_poll(); }
}
uint8_t bus_check_critical_cmd_state(void)
{
    uint8_t pending;
    OPENASC_ATOMIC {
        pending = wmv_critical_pending(&bus_instance) || critical_failure || bus_instance.faults;
    }
    return pending;
}
void bus_message_acked(uint8_t address) { (void)address; }
void bus_message_nacked(uint8_t address, uint8_t error) { (void)address; (void)error; }
#ifndef OPENASC_WMV_V2
void bus_send_ack(uint8_t address)
{
    bus_add_tx_message(configured_address, address, 0, WMV_ACK, 0, 0);
}
void bus_send_nack(uint8_t address, uint8_t error)
{
    bus_add_tx_message(configured_address, address, 0, WMV_NACK, 1, &error);
}
#endif
void bus_get_statistics(wmv_stats *stats)
{
    if (stats) { OPENASC_ATOMIC { *stats = bus_instance.stats; } }
}
uint8_t bus_get_failure(wmv_failure *failure)
{
    if(!failure) return 0;
    OPENASC_ATOMIC { *failure=bus_instance.failure; }
    return failure->reason!=WMV_FAILURE_NONE;
}
