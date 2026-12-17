/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_INTERNAL_COMM_H
#define OPENASC_INTERNAL_COMM_H
#include "comm_interface.h"
#define UC_MESSAGE_DATA_SIZE 15
#define UC_COMM_RX_TIMEOUT 10
#define UC_COMM_TX_TIMEOUT 100
#define UC_COMM_RESEND_COUNT 5
#define UC_COMM_MSG_PREAMBLE 0xfe
#define UC_COMM_MSG_POSTAMBLE 0xfd
#define UC_COMM_MSG_ACK 0xfa
#define UC_COMM_MSG_NACK 0xfb
void internal_comm_init(void (*receive)(struct_comm_interface_msg), void (*transmit)(char));
unsigned char internal_comm_poll_rx_queue(void);
unsigned char internal_comm_poll_tx_queue(void);
unsigned char internal_comm_add_tx_message(unsigned char command, unsigned char length, char *data);
void internal_comm_1ms_timer(void);
unsigned char internal_comm_check_critical_cmd_state(void);
unsigned char internal_comm_is_tx_queue_full(void);
unsigned char internal_comm_tx_idle(void);
void internal_comm_application_faults(unsigned char faults);
#endif
