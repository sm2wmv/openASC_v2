/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_AMPLIFIER_PRESETS_H
#define OPENASC_AMPLIFIER_PRESETS_H
#include <stdint.h>
void amplifier_presets_poll(void);
void amplifier_presets_status_received(void);
void amplifier_presets_reset(void);
/* An Operate/Standby toggle can change RF readiness before the next report. */
void amplifier_mode_requested(uint8_t sequence);
/* Consume a matching directed confirmation before updating the status cache. */
uint8_t amplifier_mode_confirmation(uint8_t sequence,uint8_t flags,uint8_t op_status);
uint8_t amplifier_mode_pending(void);
/* Called after enqueueing an explicit amplifier segment key (zero-based). */
void amplifier_presets_manual_recall(uint8_t segment);
void amplifier_presets_segment_selected(void);
uint8_t amplifier_presets_inhibited(void);
#endif
