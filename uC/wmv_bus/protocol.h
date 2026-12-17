/* SPDX-License-Identifier: GPL-3.0-or-later
 * openASC v2 WMV transport. Calls on an instance must be serialized by its HAL.
 * Wire: FE FE FROM TO SUM FLAGS CMD LENGTH DATA[0..15] FD, 57600 baud, 8N1.
 * SUM includes both addresses, flags, command, length and data (modulo 256).
 */
#ifndef WMV_PROTOCOL_H
#define WMV_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>

#ifndef BUS_TX_QUEUE_SIZE
#define BUS_TX_QUEUE_SIZE 12
#endif
#ifndef BUS_RX_QUEUE_SIZE
#define BUS_RX_QUEUE_SIZE 8
#endif
#define WMV_REPLY_CAPACITY BUS_RX_QUEUE_SIZE
#define WMV_PAYLOAD_MAX 15
#define WMV_FRAME_MAX 24
#define WMV_ACK_REQUEST 1
#define WMV_SYNC 0x01
#define WMV_ACK 0xfa
#define WMV_NACK 0xfb
#define WMV_SYNC_TICKS 7433U /* ceil(14745600 / ((30+1)*64)) */

typedef struct {
    uint8_t from_addr, to_addr, checksum, flags, cmd, length;
    uint8_t data[WMV_PAYLOAD_MAX];
} wmv_message;
typedef enum {
    WMV_OK, WMV_INVALID, WMV_FULL, WMV_UNSYNCHRONIZED, WMV_BLOCKED
} wmv_result;
typedef struct { uint8_t peer, command, error; } wmv_reply;
typedef struct {
    uint16_t rx_frames, tx_frames, bad_checksum, malformed, uart_errors;
    uint16_t rx_full, reply_full, retries, exhausted, sync_losses, tx_aborts;
} wmv_stats;
enum {
    WMV_FAILURE_NONE, WMV_FAILURE_ACK, WMV_FAILURE_TX,
    WMV_FAILURE_FULL, WMV_FAILURE_UNSYNCHRONIZED, WMV_FAILURE_INVALID
};
/* First failed operation since initialization, retained after its queue entry
 * is removed. Diagnostic state only; it is never part of a bus frame. */
typedef struct { uint8_t reason, address, command, attempts; } wmv_failure;
typedef struct {
    wmv_message tx[BUS_TX_QUEUE_SIZE], rx[BUS_RX_QUEUE_SIZE], incoming;
    wmv_reply replies[WMV_REPLY_CAPACITY];
    wmv_stats stats;
    wmv_failure failure;
    uint16_t phase, sync_age, master_age;
    uint8_t address, device_count, master;
    uint8_t tx_head, tx_count, rx_head, rx_count, reply_head, reply_count;
    uint8_t position, preamble, checksum, idle_ticks, divider;
    uint8_t attempts, wraps, tx_ticks, tx_kind;
    uint8_t active_address, active_command;
    uint8_t synchronized, slot_active, occupied, receiving, transmitting;
    uint8_t waiting_ack, retry_due, sync_pending, force_sync, faults;
    uint8_t critical_failed; /* Relay delivery uncertain; only initialization clears it. */
    uint8_t defer_critical_ack; /* Driver: ACK only when foreground consumes a ready command. */
} wmv_bus;

#define WMV_FAULT_SYNC 1
#define WMV_FAULT_DELIVERY 2
#define WMV_FAULT_TX 4

uint8_t wmv_init(wmv_bus *bus, uint8_t address, uint8_t master, uint8_t count);
uint8_t wmv_checksum(const wmv_message *message);
uint8_t wmv_encode(const wmv_message *message, uint8_t out[WMV_FRAME_MAX]);
wmv_result wmv_send(wmv_bus *bus, const wmv_message *message);
uint8_t wmv_receive(wmv_bus *bus, wmv_message *message);
/* A driver may inspect a queued command without acknowledging it. Consume only
 * the same head after checking its PTT interlocks; false leaves it queued. */
uint8_t wmv_peek(const wmv_bus *bus, wmv_message *message);
uint8_t wmv_consume(wmv_bus *bus, const wmv_message *message);
/* Return 1 precisely when the physical slot timer must be reset. */
uint8_t wmv_rx_byte(wmv_bus *bus, uint8_t byte);
void wmv_rx_error(wmv_bus *bus);
void wmv_tick(wmv_bus *bus);
/* Reserve one complete frame. tx_complete must follow the FINAL stop bit. */
uint8_t wmv_next_tx(wmv_bus *bus, uint8_t out[WMV_FRAME_MAX]);
void wmv_tx_complete(wmv_bus *bus);
void wmv_tx_abort(wmv_bus *bus);
/* Cancel the queued head only between frames; intentional application policy. */
uint8_t wmv_cancel_tx_head(wmv_bus *bus);
void wmv_record_failure(wmv_bus *bus, uint8_t reason, uint8_t address, uint8_t command, uint8_t attempts);
uint8_t wmv_is_critical(uint8_t command);
uint8_t wmv_critical_pending(const wmv_bus *bus);
#endif
