/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ROTATOR_USART_H
#define ROTATOR_USART_H
#include <stdint.h>
void usart0_init(uint16_t baudrate);
/* One complete frame at a time; a busy transmitter leaves the caller's
 * command pending. The bus and motor service never wait for UART bytes. */
uint8_t usart0_send_frame(const uint8_t *data, uint8_t length);
/* Byte, -1 empty, or -2 receive error (discard partial protocol frame). */
int16_t usart0_read(void);
#ifdef WMV_UPDATE_PROTOTYPE
/* Serialize STOP and status requests through the final physical stop bit. */
void usart0_guard(uint8_t enable);
uint8_t usart0_idle(void);
#endif
#endif
