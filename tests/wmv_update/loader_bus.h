/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TEST_LOADER_BUS_H
#define TEST_LOADER_BUS_H
#include "wmv_bus/protocol.h"
uint8_t loader_next_tx(wmv_bus *b, uint8_t frame[WMV_FRAME_MAX]);
#endif
