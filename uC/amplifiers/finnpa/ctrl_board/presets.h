/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FINNPA_PRESETS_H
#define FINNPA_PRESETS_H
#include <stdint.h>
#define PRESET_BANDS 6u
#define PRESET_SEGMENTS 3u
#define PRESET_COMBINATIONS 16u
#define PRESET_COUNT (PRESET_BANDS*PRESET_SEGMENTS*PRESET_COMBINATIONS)
#define PRESET_OLD_ADDRESS 1u
#define PRESET_OLD_SIZE 72u
#define PRESET_FORMAT_ADDRESS 73u
#define PRESET_SLOT_ADDRESS 78u /* Slot and its CRC in the old four-byte gap. */
#define PRESET_TABLE_ADDRESS 82u
#define PRESET_TABLE_SIZE (PRESET_COUNT*4u)
#define PRESET_JOURNAL_ADDRESS (PRESET_TABLE_ADDRESS+PRESET_TABLE_SIZE)
/* Boot only, with amplifier outputs disabled. Never writes the old table. */
void presets_init(void);
/* Ambiguous recovery or a failed write blocks all recalls and saves. */
uint8_t presets_faulted(void);
uint8_t presets_get(uint8_t band, uint8_t segment, uint8_t combination,
                    uint16_t *tune, uint16_t *load);
uint8_t presets_save(uint8_t band, uint8_t segment, uint8_t combination,
                     uint16_t tune, uint16_t load);
/* Starts at most one EEPROM byte write; never waits for a write to finish. */
void presets_poll(void);
uint8_t presets_busy(void);
#endif
