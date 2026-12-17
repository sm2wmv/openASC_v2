/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_EEPROM_LAYOUT_H
#define OPENASC_EEPROM_LAYOUT_H
/* Layout 6: 11 bands, up to 5 segments each. Requires explicit configuration.
 * Slots leave room for every AVR record and keep writes within the 32 KiB chip. */
#define EEPROM_ANTENNA_BASE 256u
#define EEPROM_RX_BASE 5888u
#define EEPROM_RADIO_BASE 6400u
#define EEPROM_PTT_BASE 6528u
#define EEPROM_BAND_BASE 6656u
#define EEPROM_SETTINGS_BASE 8064u
#define METER_SETTINGS_ADDRESS 8176u
#define METER_SCALES_ADDRESS 8184u
#define RADIO_POLICY_ADDRESS 8211u
#define TXRX_POLICY_ADDRESS 8217u
#define CAT_OPTIONS_ADDRESS 8223u
#define RADIO_FEATURES_ADDRESS 8229u
#define SEGMENT_TUNE_ADDRESS 8248u
#define EEPROM_RUNTIME_BASE 8320u
#define EEPROM_SUBMENU_BASE 8448u
#define EEPROM_LAYOUT_END 19712u
#endif
