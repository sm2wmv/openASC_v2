/* SPDX-License-Identifier: GPL-3.0-or-later
 * Legacy API over the independent transport. Always restore interrupt state.
 */
#include "bus.h"
#include "bus_port.h"
#include "bus_ping.h"
#include <string.h>
#include <util/atomic.h>
wmv_bus bus_instance;
static uint8_t configured_address;
static uint8_t critical_failure;

void __attribute__((weak)) bus_application_tx_changed(void) {}
void __attribute__((weak)) bus_application_faults(uint8_t faults) { (void)faults; }
static void reset_transport(uint8_t master,uint8_t count)
{
    wmv_init(&bus_instance,configured_address,master,count);
#if defined(DEVICE_TYPE_DRIVER_UNIT_V2)
    bus_instance.defer_critical_ack=1;
#endif
}
void bus_init(void)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        reset_transport(0,0);
        critical_failure = 0;
        bus_port_init();
    }
    bus_ping_init();
}
void bus_set_address(uint8_t address)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if (bus_instance.transmitting) return;
        configured_address = address;
        reset_transport(bus_instance.master,bus_instance.device_count);
    }
}
uint8_t bus_get_address(void) { return configured_address; }
void bus_set_is_master(uint8_t master, uint8_t count)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if (!bus_instance.transmitting)
            reset_transport(master,count);
    }
}
uint8_t bus_is_master(void) { return bus_instance.master; }
void bus_set_device_count(uint8_t count)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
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
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        result = bus_instance.synchronized && configured_address < bus_instance.device_count;
    }
    return result;
}
uint8_t bus_tx_available(void)
{
    uint8_t available;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { available=BUS_TX_QUEUE_SIZE-bus_instance.tx_count; }
    return available;
}
uint8_t bus_tx_idle(void)
{
    uint8_t idle;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { idle=!bus_instance.tx_count && !bus_instance.transmitting && !bus_instance.reply_count; }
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
    m->checksum = wmv_checksum(m);
    return 1;
}
bus_result bus_add_tx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data)
{
    BUS_MESSAGE message;
    bus_result result = WMV_INVALID;
    if (make_message(&message, from, to, flags, command, length, data)) {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { result = wmv_send(&bus_instance, &message); }
    }
    if (result != WMV_OK && wmv_is_critical(command)) critical_failure = 1;
    bus_application_tx_changed();
    return result;
}
bus_result bus_add_rx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data)
{
    BUS_MESSAGE message;
    bus_result result = WMV_FULL;
    if (!make_message(&message, from, to, flags, command, length, data)) return WMV_INVALID;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if (bus_instance.rx_count < BUS_RX_QUEUE_SIZE) {
            uint8_t index = (uint8_t)((bus_instance.rx_head + bus_instance.rx_count) % BUS_RX_QUEUE_SIZE);
            bus_instance.rx[index] = message; ++bus_instance.rx_count; result = WMV_OK;
        }
    }
    return result;
}
uint8_t bus_check_rx_status(BUS_MESSAGE *message)
{
    uint8_t result;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { result = wmv_receive(&bus_instance, message); }
    return result;
}
uint8_t bus_peek_rx_message(BUS_MESSAGE *message)
{
    uint8_t result;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { result=wmv_peek(&bus_instance,message); }
    return result;
}
uint8_t bus_consume_rx_message(const BUS_MESSAGE *message)
{
    uint8_t result;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { result=wmv_consume(&bus_instance,message); }
    return result;
}
void bus_check_tx_status(void)
{
    uint8_t faults;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        bus_port_poll();
        faults = bus_instance.faults; bus_instance.faults = 0;
    }
    if (critical_failure || bus_instance.critical_failed) faults |= WMV_FAULT_DELIVERY;
    if (faults) bus_application_faults(faults);
}
void bus_check_ack_list(void)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { bus_port_poll(); }
}
uint8_t bus_check_critical_cmd_state(void)
{
    uint8_t pending;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        pending = wmv_critical_pending(&bus_instance) || critical_failure || bus_instance.faults;
    }
    return pending;
}
void bus_message_acked(uint8_t address) { (void)address; }
void bus_message_nacked(uint8_t address, uint8_t error) { (void)address; (void)error; }
void bus_send_ack(uint8_t address)
{
    bus_add_tx_message(configured_address, address, 0, WMV_ACK, 0, 0);
}
void bus_send_nack(uint8_t address, uint8_t error)
{
    bus_add_tx_message(configured_address, address, 0, WMV_NACK, 1, &error);
}
void bus_get_statistics(wmv_stats *stats)
{
    if (stats) { ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { *stats = bus_instance.stats; } }
}
