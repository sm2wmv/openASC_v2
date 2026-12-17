/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BUS_H
#define OPENASC_BUS_H
#include "protocol.h"
#define BUS_MESSAGE_DATA_SIZE WMV_PAYLOAD_MAX
#define BUS_BROADCAST_ADDR 0
#define BUS_MSG_PREAMBLE 0xfe
#define BUS_MSG_POSTAMBLE 0xfd
#define BUS_MSG_ACK WMV_ACK
#define BUS_MSG_NACK WMV_NACK
#define BUS_MESSAGE_FLAGS_NEED_ACK 0
#define BUS_CHECKSUM_ERROR 0
#define BUS_MAX_RESENDS 8
#define DEF_NR_DEVICES 25
#define DEFAULT_STARTUP_DELAY 90
#define BUS_DEVICE_STATUS_MESSAGE_INTERVAL 1500
#define BUS_MASTER_SYNC_INTERVAL 1000
#define BUS_SYNC_TIMEOUT_LIMIT 6000
#define BUS_ACK_WRAPAROUND_LIMIT 5
#define BUS_TIMEOUT_LIMIT 5
#define BUS_TIME_MULTIPLIER 4
#define BUS_TIME_INTERRUPT_INTERVAL 130
#define BUS_TIME_FRAME_LIMIT 520
#define BUS_SLOT_DEAD_TIME 130
#define DEVICE_ID_MAINBOX 1
#define DEVICE_ID_DRIVER_POS 2
#define DEVICE_ID_DRIVER_NEG 3
#define DEVICE_ID_ROTATOR_UNIT 4
#define DEVICE_ID_COMPUTER 5
#define DEVICE_ID_POWERMETER_PICKUP 6
#define DEVICE_ID_GENERAL_IO 7
#define DEVICE_ID_GENERAL_IO_SUPPORT 8
#define DEVICE_ID_STN_CTRL_BOARD 9
#define DEVICE_ID_AMP_CTRL_BOARD 10
typedef wmv_message BUS_MESSAGE;
typedef wmv_result bus_result;
void bus_init(void);
void bus_set_address(uint8_t address);
uint8_t bus_get_address(void);
void bus_set_is_master(uint8_t master, uint8_t count);
uint8_t bus_is_master(void);
void bus_set_device_count(uint8_t count);
uint8_t bus_get_device_count(void);
uint8_t bus_allowed_to_send(void);
uint8_t bus_tx_available(void);
uint8_t bus_tx_idle(void);
bus_result bus_add_tx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data);
/* Return the allocated request sequence in its ACK representation (bits
 * 7..1), or zero for failed submissions and unnumbered traffic. */
bus_result bus_add_tx_message_tracked(uint8_t from, uint8_t to, uint8_t flags, uint8_t command,
                                      uint8_t length, const uint8_t *data, uint8_t *sequence);
#ifdef WMV_TRANSACTIONS
/* True while the application frame is still behind other work or an OPEN. */
uint8_t bus_tx_request_unsent(uint8_t address, uint8_t sequence);
#endif
bus_result bus_add_rx_message(uint8_t from, uint8_t to, uint8_t flags, uint8_t command, uint8_t length, const uint8_t *data);
uint8_t bus_check_rx_status(BUS_MESSAGE *message);
uint8_t bus_peek_rx_message(BUS_MESSAGE *message);
uint8_t bus_consume_rx_message(const BUS_MESSAGE *message);
void bus_check_tx_status(void);
void bus_check_ack_list(void);
uint8_t bus_check_critical_cmd_state(void);
/* ACK/NACK are consumed inside the transport. Retained for old application code. */
void bus_message_acked(uint8_t address);
void bus_message_nacked(uint8_t address, uint8_t error);
#ifndef OPENASC_WMV_V2
void bus_send_ack(uint8_t address);
void bus_send_nack(uint8_t address, uint8_t error);
#endif
void bus_get_statistics(wmv_stats *stats);
/* Atomic snapshot of the first bus failure since initialization. */
uint8_t bus_get_failure(wmv_failure *failure);
/* Application hooks run in the calling foreground context, never the bus ISR. */
void bus_application_tx_changed(void);
void bus_application_faults(uint8_t faults);
/* Policy hook also runs under the ISR interrupt lock: no waits or side effects. */
uint8_t bus_application_tx_permitted(const BUS_MESSAGE *message);
#endif
