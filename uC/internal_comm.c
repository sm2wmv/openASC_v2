/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "atomic.h"
#include "internal_comm.h"
#include "relay_commands.h"
static serial_link link;
static sl_message tx[INTERNAL_COMM_TX_QUEUE_SIZE], rx[INTERNAL_COMM_RX_QUEUE_SIZE];
static void (*receive_callback)(struct_comm_interface_msg);
static uint8_t critical_failure;
#define LINK_STATUS UCSR0A
#define LINK_CONTROL UCSR0B
#define LINK_DATA UDR0
#define LINK_RX_VECTOR USART0_RX_vect
#define LINK_DATA_VECTOR USART0_UDRE_vect
#define LINK_TX_VECTOR USART0_TX_vect
#include "serial_avr.inc"
void __attribute__((weak)) internal_comm_application_faults(unsigned char faults) { (void)faults; }
void internal_comm_init(void (*receive)(struct_comm_interface_msg), void (*transmit)(char))
{
    (void)transmit; /* AVR owns TX interrupts; retained callback parameter for source compatibility. */
    OPENASC_ATOMIC {
        sl_init(&link,tx,INTERNAL_COMM_TX_QUEUE_SIZE,rx,INTERNAL_COMM_RX_QUEUE_SIZE,15,100,6);
        wire_length = wire_position = critical_failure = 0;
        receive_callback = receive;
    }
}
unsigned char internal_comm_add_tx_message(unsigned char command, unsigned char length, char *data)
{
    uint8_t accepted;
    OPENASC_ATOMIC {
        accepted = sl_send(&link,command,length,data);
        if (!accepted && relay_command_is_critical(command)) critical_failure = 1;
    }
    return accepted;
}
unsigned char internal_comm_poll_rx_queue(void)
{
    sl_message message;
    uint8_t received;
    OPENASC_ATOMIC { received = sl_receive(&link,&message); }
    if (received && receive_callback) receive_callback(message);
    return received;
}
unsigned char internal_comm_poll_tx_queue(void)
{
    uint8_t sent, faults;
    OPENASC_ATOMIC {
        sent = serial_port_poll(); faults = link.faults; link.faults = 0;
    }
    if (critical_failure) faults |= SL_FAULT_TX_FULL;
    if (link.critical_failed) faults |= SL_FAULT_DELIVERY;
    if (faults) internal_comm_application_faults(faults);
    return sent;
}
void internal_comm_1ms_timer(void)
{
    OPENASC_ATOMIC { sl_tick(&link); }
}
unsigned char internal_comm_check_critical_cmd_state(void)
{
    uint8_t pending;
    OPENASC_ATOMIC { pending = critical_failure || sl_critical_pending(&link); }
    return pending;
}
unsigned char internal_comm_is_tx_queue_full(void)
{
    uint8_t full;
    OPENASC_ATOMIC { full = link.tx_count == link.tx_capacity; }
    return full;
}
unsigned char internal_comm_tx_idle(void)
{
    uint8_t idle;
    OPENASC_ATOMIC { idle=!link.tx_count && !link.transmitting && !link.reply_count && !wire_length; }
    return idle;
}
