/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_GENERAL_IO_LOADER_H
#define OPENASC_GENERAL_IO_LOADER_H
#include "bus_pages.h"
#if (OPENASC_GENERAL_IO < FW_DRIVER_V2 || OPENASC_GENERAL_IO > FW_RS232_GREEN_HERON) && !FW_IS_PICKUP(OPENASC_GENERAL_IO)
#error Select a supported bus hardware profile
#endif

typedef struct {
    page_receiver pages;
    uint8_t header[FW_HEADER], state, group;
} gi_loader;
enum { GI_WAIT, GI_RECEIVING, GI_VERIFIED };
enum { GI_IGNORE, GI_REPLY, GI_LAUNCH };
uint8_t gi_process(gi_loader *loader,wmv_update_scope id,const wmv_message *m,wmv_message *reply);

#include "wmv_bus/update_frames.h"
#endif
