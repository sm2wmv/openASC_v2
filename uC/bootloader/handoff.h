/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BOOT_HANDOFF_H
#define OPENASC_BOOT_HANDOFF_H
#include "protocol.h"
#include <avr/io.h>
#include <avr/pgmspace.h>
/* Both linker invocations reserve 16 bytes above __stack. The front MCU
 * carries a checked HELLO through its controlled watchdog restart. The
 * motherboard enters the boot vector without dropping PB7 on a chip reset. */
#define BOOT_MAIL ((volatile uint8_t *)(RAMEND-15u))
#define BOOT_SETUP 0x53
#define BOOT_REQUEST 0xb7
static inline uint8_t boot_flash_byte(uint32_t address)
{
#if defined(__AVR_ATmega32__) || defined(__AVR_ATmega32A__)
    return pgm_read_byte((uint16_t)address);
#else
    return pgm_read_byte_far(address);
#endif
}
static inline uint8_t boot_loader_tag(uint8_t board)
{
    uint8_t tag[8],i;
    for(i=0;i<8;i++) tag[i]=boot_flash_byte(FLASHEND-7UL+i);
    return fw_prefix(tag) && tag[5]==board && tag[6]=='B' ? tag[7] : 0;
}
static inline uint8_t boot_group_installed(uint8_t board)
{
#ifdef OPENASC_GENERAL_IO
    return boot_loader_tag(board)=='3';
#else
    (void)board;
    return 0;
#endif
}
/* Only this revision can supply SYNC while the driver's application is
 * erased. Older B3 loaders have the same normal tag on the last 8 bytes. */
static inline uint8_t boot_master_installed(void)
{
    return boot_group_installed(FW_DRIVER_V2) &&
           boot_flash_byte(FLASHEND-11UL)=='M' && boot_flash_byte(FLASHEND-10UL)=='S' &&
           boot_flash_byte(FLASHEND-9UL)=='0' && boot_flash_byte(FLASHEND-8UL)=='1';
}
static inline uint8_t boot_installed(uint8_t board)
{
    uint8_t tag=boot_loader_tag(board);
#ifdef OPENASC_GENERAL_IO
    return (board<=FW_GENIO_SK3W && tag=='2') || tag=='3';
#else
    return tag=='L';
#endif
}
static inline void boot_handoff(const uint8_t *hello)
{
    uint8_t i;
    for(i=0;i<FW_REQUEST;i++) BOOT_MAIL[i+1]=hello[i];
    BOOT_MAIL[0]=BOOT_REQUEST;
}
#endif
