/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_FRONT_USART_H
#define OPENASC_FRONT_USART_H
#include <stdint.h>
void usart0_init(unsigned int baudrate);
void usart1_init(unsigned int baudrate,unsigned char stopbits);
void usart3_init(unsigned int baudrate,unsigned char stopbits);
/* USART1/3 bridge CAT traffic, separating owned ASCII/CI-V poll replies from the
 * logger's stream. RX observation shares a fixed buffer with setup mode. */
void usart_set_cat_mode(uint8_t enabled,uint8_t model);
/* Select after set_cat_mode, before enabling UARTs. Setup resets to USB setup. */
void usart_set_cat_usb(uint8_t enabled);
void usart_1ms_tick(void);
/* Internal observation results, not wire protocol values. */
#define USART_RX_INVALIDATE 3u
#define USART_RX_BINARY 3u /* plus YAESU_* reply kind on its first byte */
/* 0 empty, 1 byte, 2 receive loss (buffer flushed, reset the parser),
 * 3 state invalidated (no byte), 3+kind first byte of a tracked binary reply. */
uint8_t usart_receive(uint8_t *byte);
uint8_t usart1_write(const uint8_t *data,uint8_t length);
uint8_t usart1_tx_free(void);
uint8_t usart1_tx_idle(void);
/* Stop CAT forwarding only after both physical transmitters have drained. */
uint8_t usart_begin_setup(void);
/* Adds whole read requests only at a quiet PC/radio command boundary.
 * ASCII IF/FA/FB/FT/OI reads have private replies; outstanding logger reads
 * take priority. AI is read once before injecting polls, never set. With
 * logger auto-info enabled, return 2 (monitor instead); 1 queued, 0 retry. */
/* In USB-source mode these APIs send on USART1. Router owns logger sharing,
 * replies are never echoed, and polling continues regardless of radio AI state. */
/* CI-V reads use controller E1. Reserve E1 on the bridged bus; replies and
 * echoes to/from E1 stay private after the first poll, including late replies.
 * If the logger uses E1 or the radio rejects a read, pause until reinitialised. */
/* MP/MKV accepts only flags + VFO read commands. Complete five-byte logger
 * commands wait in a bounded queue during a reply. Loss/timeout stops this
 * unframed bridge until reinitialisation; private tails never become public. */
uint8_t usart3_poll(const uint8_t *data,uint8_t length);
/* Foreground service for one-at-a-time FTDX101 USB queries. TX policy applies
 * between queries as well as at the beginning of a poll/context check. */
void usart3_poll_continue(uint8_t polling_allowed,uint8_t transmitting);
/* Bounded preamp and band-power control operations; never arbitrary CAT strings.
 * SET queues the write and a readback together. Returns 1 only when queued.
 * FTDX101 USB preamp operations use a 25 ms reply gap and may replace unsent
 * ordinary polls. Sent queries and power-verification contexts always finish. */
enum { CAT_CONTROL_FREQ=1, CAT_CONTROL_PREAMP, CAT_CONTROL_OPTIONS, CAT_CONTROL_RX_PATH, CAT_CONTROL_SET_PREAMP,
    CAT_CONTROL_TX_CONTEXT, CAT_CONTROL_IC, CAT_CONTROL_SET_POWER };
uint8_t usart3_control(uint8_t operation,uint8_t value);
uint8_t usart_control_epoch(void);
/* Auto-info may be silent while frequency is unchanged; do not time out this
 * passive fallback as if it were an unanswered active poll. */
uint8_t usart_cat_monitoring(void);
/* Latched diagnostics: RX loss=1, PC TX overflow=2, radio TX overflow=4,
 * CAT poll timeout/error or ownership counter overflow=8, CI-V E1 conflict=16. */
uint8_t usart_take_faults(void);
#endif
