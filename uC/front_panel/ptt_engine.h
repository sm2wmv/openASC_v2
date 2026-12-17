/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PTT_ENGINE_H
#define OPENASC_PTT_ENGINE_H
#include <stdint.h>
#include "sequencer.h"
enum { PTT_OUT_RADIO, PTT_OUT_AMP, PTT_OUT_INHIBIT, PTT_OUT_TX, PTT_OUTPUTS };
enum { PTT_IDLE, PTT_TRANSMITTING, PTT_RELEASING };
typedef struct {
    uint32_t due[PTT_OUTPUTS];
    struct_ptt_sequencer profile;
    uint8_t phase, held, suppressed, outputs, pending;
} ptt_engine;
void ptt_engine_input(ptt_engine *engine, uint8_t source, uint8_t pressed);
void ptt_engine_poll(ptt_engine *engine, const struct_ptt *config, uint8_t allowed, uint32_t now);
void ptt_engine_lock(ptt_engine *engine, uint32_t now);
#endif
