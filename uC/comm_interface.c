/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "atomic.h"
#include "comm_interface.h"
#if !defined(COMM_UART_INTERFACE1)
#error The openASC motherboard computer link uses USART1
#endif
static serial_link link;
static sl_message tx[COMM_INTERFACE_TX_QUEUE_SIZE], rx[COMM_INTERFACE_RX_QUEUE_SIZE];
static void (*receive_callback)(struct_comm_interface_msg);
static void (*failure_callback)(void);
#define LINK_STATUS UCSR1A
#define LINK_CONTROL UCSR1B
#define LINK_DATA UDR1
#define LINK_RX_VECTOR USART1_RX_vect
#define LINK_DATA_VECTOR USART1_UDRE_vect
#define LINK_TX_VECTOR USART1_TX_vect
#include "serial_avr.inc"
void comm_interface_init(void (*receive)(struct_comm_interface_msg), void (*transmit)(char))
{
    (void)transmit;
    OPENASC_ATOMIC {
        sl_init(&link,tx,COMM_INTERFACE_TX_QUEUE_SIZE,rx,COMM_INTERFACE_RX_QUEUE_SIZE,20,20,7);
        wire_length = wire_position = 0;
        receive_callback = receive; failure_callback = 0;
    }
}
void comm_interface_set_resend_ptr(void (*callback)(void)) { failure_callback = callback; }
unsigned char comm_interface_add_tx_message(unsigned char command, unsigned char length, char *data)
{
    uint8_t accepted;
    OPENASC_ATOMIC { accepted = sl_send(&link,command,length,data); }
    return !accepted; /* Historical PC API returns zero on success. */
}
void comm_interface_poll_rx_queue(void)
{
    sl_message message;
    uint8_t received;
    OPENASC_ATOMIC { received = sl_receive(&link,&message); }
    if (received && receive_callback) receive_callback(message);
}
void comm_interface_poll_tx_queue(void)
{
    uint8_t faults;
    OPENASC_ATOMIC { serial_port_poll(); faults = link.faults; link.faults = 0; }
    if ((faults & SL_FAULT_DELIVERY) && failure_callback) failure_callback();
}
void comm_interface_1ms_tick(void) { OPENASC_ATOMIC { sl_tick(&link); } }
