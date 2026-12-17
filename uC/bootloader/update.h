/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BOOT_UPDATE_H
#define OPENASC_BOOT_UPDATE_H
#include "protocol.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Implemented by the AVR adapter or the host's simulated flash. */
uint8_t flash_read(uint32_t address);
uint8_t flash_page(uint32_t address,const uint8_t *bytes);
typedef struct {
    uint8_t header[FW_HEADER],page[FW_PAGE];
    uint32_t next;
    uint8_t active;
} fw_update;
uint8_t fw_bootable(uint8_t target);
uint8_t fw_verify_image(const uint8_t *header);
uint8_t fw_process(fw_update *update,uint8_t target,const uint8_t *packet,uint8_t length);
#ifdef __cplusplus
}
#endif
#endif
