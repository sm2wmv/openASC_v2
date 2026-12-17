/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_LOADER_H
#define OPENASC_LOADER_H
#include "protocol.h"
#ifdef __AVR__
#if defined(__AVR_ATmega2560__)
#define BOARD FW_FRONT
#define BOOT_START FW_FRONT_BOOT
#elif defined(__AVR_ATmega128__)
#define BOARD FW_MOTHERBOARD
#define BOOT_START FW_MB_BOOT
#else
#error Wrong processor for openASC bootloader
#endif
#endif
#if BOARD != FW_FRONT && BOARD != FW_MOTHERBOARD
#error Select a supported board
#endif

/* 14,400 ticks per second on both boards. */
uint16_t clock_ticks(void);
uint8_t read_byte(uint8_t usb,uint16_t start,uint16_t ticks,uint8_t *out);
void send_bytes(uint8_t usb,const uint8_t *p,uint8_t n);
void discard_internal_input(void);
uint8_t programming_allowed(void);
void launch(uint8_t setup) __attribute__((noreturn));
void run_loader(const uint8_t *hello) __attribute__((noreturn));
#endif
