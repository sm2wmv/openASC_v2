/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_FREQUENCY_DISPLAY_H
#define OPENASC_FREQUENCY_DISPLAY_H
#include <stdint.h>
void frequency_display_init(uint8_t frequency_seconds,uint8_t segment_seconds);
void frequency_display_poll(void);
void frequency_display_segment(void);
void frequency_display_clear(void);
/* Format a temporary override or the permanent frequency status field. */
uint8_t frequency_display_text(char *text,uint8_t size,uint8_t permanent);
#endif
