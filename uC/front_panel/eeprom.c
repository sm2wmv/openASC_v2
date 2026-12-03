/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Legacy EEPROM ABI retained.
 */
#include <string.h>
#include <avr/eeprom.h>
#include "eeprom.h"
#include "eeprom_m24.h"
static struct_eeprom_table eeprom_table;
static unsigned char storage_fault;
unsigned char eeprom_is_healthy(void) { return !storage_fault; }
unsigned char eeprom_read_startup_byte(void) { return eeprom_read_byte((const unsigned char *)EEPROM_STARTUP_BYTE_ADDR); }
void eeprom_write_startup_byte(unsigned char value) { eeprom_update_byte((unsigned char *)EEPROM_STARTUP_BYTE_ADDR, value); }
static void read_record(unsigned int address, void *data, unsigned int size)
{
    if (!data) { storage_fault = 1; return; }
    memset(data, 0, size);
    if (storage_fault) return;
    if (eeprom_m24_read_block(address, size, data)) storage_fault = 1;
}
static void write_record(unsigned int address, const void *data, unsigned int size)
{
    if (storage_fault) return;
    if (!data || eeprom_m24_write_block(address, size, (unsigned char *)data)) storage_fault = 1;
}
static unsigned char valid_band(unsigned char band) { return band >= 1 && band <= BAND_MAX; }
static unsigned int submenu_address(unsigned char band, unsigned char antenna)
{
    if (!valid_band(band) || antenna >= 4) return 0;
    switch (antenna) {
    case 0: return eeprom_table.antenna1_sub_menu[band-1];
    case 1: return eeprom_table.antenna2_sub_menu[band-1];
    case 2: return eeprom_table.antenna3_sub_menu[band-1];
    default: return eeprom_table.antenna4_sub_menu[band-1];
    }
}
void eeprom_read_table(void)
{
    unsigned char i;
    storage_fault = 0;
    read_record(0, &eeprom_table, sizeof eeprom_table);
    if (eeprom_table.struct_size != sizeof eeprom_table) storage_fault = 1;
    /* This layout is fixed in every legacy table writer. A damaged pointer
     * must not redirect a valid configuration write into another record. The
     * unused RX submenu pointers had no defined legacy values; ignore them. */
    for (i=0; i<9; ++i) {
        if (eeprom_table.antenna[i] != 256u+512u*i ||
            eeprom_table.band[i] != 8448u+128u*i ||
            eeprom_table.antenna1_sub_menu[i] != 9856u+1024u*i ||
            eeprom_table.antenna2_sub_menu[i] != 10112u+1024u*i ||
            eeprom_table.antenna3_sub_menu[i] != 10368u+1024u*i ||
            eeprom_table.antenna4_sub_menu[i] != 10624u+1024u*i) storage_fault=1;
    }
    if (eeprom_table.rx_antennas != 4864 || eeprom_table.radio_settings != 8192 ||
        eeprom_table.struct_ptt != 8320 || eeprom_table.settings != 9600 ||
        eeprom_table.runtime_settings != 9728) storage_fault=1;
}
void eeprom_create_table(void)
{
    unsigned char i;
    storage_fault=0; /* Explicit setup/recovery command permits rebuilding the table. */
    memset(&eeprom_table, 0, sizeof eeprom_table);
    eeprom_table.struct_size = sizeof eeprom_table;
    for (i = 0; i < 9; ++i) {
        eeprom_table.antenna[i] = 256u + 512u * i;
        eeprom_table.band[i] = 8448u + 128u * i;
        eeprom_table.antenna1_sub_menu[i] = 9856u + 1024u * i;
        eeprom_table.antenna2_sub_menu[i] = 10112u + 1024u * i;
        eeprom_table.antenna3_sub_menu[i] = 10368u + 1024u * i;
        eeprom_table.antenna4_sub_menu[i] = 10624u + 1024u * i;
    }
    eeprom_table.rx_antennas = 4864;
    eeprom_table.radio_settings = 8192;
    eeprom_table.struct_ptt = 8320;
    eeprom_table.settings = 9600;
    eeprom_table.runtime_settings = 9728;
    write_record(0, &eeprom_table, sizeof eeprom_table);
}
void eeprom_get_antenna_data(struct_antenna *data, unsigned char band)
{
    if (!valid_band(band)) { memset(data, 0, sizeof *data); return; }
    read_record(eeprom_table.antenna[band-1], data, sizeof *data);
}
void eeprom_get_band_data(unsigned char band, struct_band *data)
{
    if (!valid_band(band)) { memset(data, 0, sizeof *data); return; }
    read_record(eeprom_table.band[band-1], data, sizeof *data);
}
void eeprom_save_ant_structure(unsigned char band, struct_antenna *data)
{ if (valid_band(band)) write_record(eeprom_table.antenna[band-1], data, sizeof *data); }
void eeprom_save_band_data(unsigned char band, struct_band *data)
{ if (valid_band(band)) write_record(eeprom_table.band[band-1], data, sizeof *data); }

#define RECORD_ACCESS(getter, setter, type, field) \
    void getter(type *data) { read_record(eeprom_table.field, data, sizeof *data); } \
    void setter(type *data) { write_record(eeprom_table.field, data, sizeof *data); }
RECORD_ACCESS(eeprom_get_rx_antenna_data, eeprom_save_rx_ant_structure, struct_rx_antennas, rx_antennas)
RECORD_ACCESS(eeprom_get_settings_structure, eeprom_save_settings_structure, struct_setting, settings)
RECORD_ACCESS(eeprom_get_radio_settings_structure, eeprom_save_radio_settings_structure, struct_radio_settings, radio_settings)
RECORD_ACCESS(eeprom_get_ptt_data, eeprom_save_ptt_data, struct_ptt, struct_ptt)
RECORD_ACCESS(eeprom_get_runtime_settings, eeprom_save_runtime_settings, struct_runtime_settings, runtime_settings)

#define SUBMENU_ACCESS(kind, type) \
    void eeprom_get_ant_sub_menu_##kind##_structure(unsigned char band, unsigned char antenna, type *data) { \
        unsigned int address = submenu_address(band, antenna); \
        if (address) read_record(address, data, sizeof *data); else memset(data, 0, sizeof *data); \
    } \
    void eeprom_save_ant_sub_menu_##kind##_structure(unsigned char band, unsigned char antenna, type *data) { \
        unsigned int address = submenu_address(band, antenna); \
        if (address) write_record(address, data, sizeof *data); \
    }
SUBMENU_ACCESS(array, struct_sub_menu_array)
SUBMENU_ACCESS(stack, struct_sub_menu_stack)
