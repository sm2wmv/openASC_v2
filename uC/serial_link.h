/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SERIAL_LINK_H
#define OPENASC_SERIAL_LINK_H
#include <stdint.h>
#ifndef SL_PAYLOAD_MAX
#define SL_PAYLOAD_MAX 20
#endif
#define SL_FRAME_MAX (SL_PAYLOAD_MAX + 6)
typedef struct { uint8_t checksum, cmd, length; char data[SL_PAYLOAD_MAX]; } sl_message;
typedef struct {
    sl_message *tx, *rx, incoming;
    uint8_t tx_capacity, rx_capacity, max_payload, retry_ms, max_attempts;
    uint8_t tx_head, tx_count, rx_head, rx_count;
    uint8_t position, preamble, receiving, checksum, rx_age, tx_age;
    uint8_t waiting_ack, retry_due, attempts, transmitting, tx_age_physical;
    uint32_t replies; /* FIFO bits: 1 = NACK, 0 = ACK, oldest in bit zero. */
    uint8_t reply_count, faults;
    uint8_t critical_failed; /* Relay delivery uncertain; only initialization clears it. */
} serial_link;
#define SL_FAULT_DELIVERY 1
#define SL_FAULT_RX_FULL 2
#define SL_FAULT_TX_FULL 4
void sl_init(serial_link *link, sl_message *tx, uint8_t tx_capacity,
             sl_message *rx, uint8_t rx_capacity, uint8_t payload_max,
             uint8_t retry_ms, uint8_t attempts);
uint8_t sl_send(serial_link *link, uint8_t command, uint8_t length, const char *data);
uint8_t sl_receive(serial_link *link, sl_message *message);
void sl_rx_byte(serial_link *link, uint8_t byte);
void sl_rx_error(serial_link *link);
void sl_tick(serial_link *link);
uint8_t sl_next_tx(serial_link *link, uint8_t frame[SL_FRAME_MAX]);
void sl_tx_complete(serial_link *link);
uint8_t sl_critical_pending(const serial_link *link);
#endif
