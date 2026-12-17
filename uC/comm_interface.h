/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_COMM_INTERFACE_H
#define OPENASC_COMM_INTERFACE_H
#include "serial_link.h"
#define COMM_INTERFACE_DATA_LENGTH SL_PAYLOAD_MAX
#define COMM_INTERFACE_RESEND_COUNT 6
typedef sl_message struct_comm_interface_msg;
void comm_interface_init(void (*receive)(struct_comm_interface_msg), void (*transmit)(char));
void comm_interface_set_resend_ptr(void (*callback)(void));
void comm_interface_poll_tx_queue(void);
void comm_interface_poll_rx_queue(void);
void comm_interface_1ms_tick(void);
unsigned char comm_interface_add_tx_message(unsigned char command, unsigned char length, char *data);
#endif
