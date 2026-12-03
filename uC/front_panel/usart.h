/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_FRONT_USART_H
#define OPENASC_FRONT_USART_H
#include <stdint.h>
void usart0_init(unsigned int baudrate);
void usart1_init(unsigned int baudrate,unsigned char stopbits);
void usart3_init(unsigned int baudrate,unsigned char stopbits);
/* USART1/3 form a transparent CAT bridge except during setup. RX observation
 * shares a fixed buffer because CAT and setup are mutually exclusive. */
void usart_set_cat_mode(uint8_t enabled,uint8_t model);
void usart_1ms_tick(void);
/* 0 empty, 1 byte, 2 receive loss (buffer flushed, reset the parser). */
uint8_t usart_receive(uint8_t *byte);
uint8_t usart1_write(const uint8_t *data,uint8_t length);
uint8_t usart1_tx_free(void);
uint8_t usart1_tx_idle(void);
/* Adds a whole CAT request only at a quiet PC/radio command boundary. */
uint8_t usart3_poll(const uint8_t *data,uint8_t length);
/* Latched diagnostics: RX loss=1, PC TX overflow=2, radio TX overflow=4. */
uint8_t usart_take_faults(void);
#endif
