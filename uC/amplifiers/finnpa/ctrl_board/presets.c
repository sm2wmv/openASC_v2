/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 * Preserve the original AVR little-endian tuning tables at addresses 1 and 82.
 */
#include "presets.h"
#include <avr/eeprom.h>
#include <string.h>
static uint16_t tune_table[PRESET_COUNT], load_table[PRESET_COUNT];
static uint8_t dirty[(PRESET_COUNT+7u)/8u];
static uint16_t dirty_count, active_slot;
static uint8_t phase, fault, record[8], slot_copy[4];
#define FORMAT_COPYING 0x3cu
#define FORMAT_READY 0xa5u
#define JOURNAL_LEGACY 0xa7u
#define JOURNAL_VALID 0x5au
#define JOURNAL_MARKER (PRESET_JOURNAL_ADDRESS+8u)
enum { WRITE_RECORD=1, WRITE_SLOT=9, COMMIT=13, WRITE_PAIR=14, CLEAR_MARKER=18 };
static const uint8_t format_magic[4]={'F','P',1,0xd7};
static uint8_t *ee(uint16_t address) { return (uint8_t *)(uintptr_t)address; }
static uint16_t word(const uint8_t *p) { return (uint16_t)p[0]|((uint16_t)p[1]<<8); }
static void put_word(uint8_t *p,uint16_t value) { p[0]=(uint8_t)value; p[1]=(uint8_t)(value>>8); }
static uint16_t checksum(const uint8_t *p,uint8_t count)
{
    uint8_t i,j; uint16_t crc=0xffff;
    for(i=0;i<count;++i) {
        crc^=(uint16_t)p[i]<<8;
        for(j=0;j<8;++j) crc=(crc&0x8000u) ? (uint16_t)((crc<<1)^0x1021u) : (uint16_t)(crc<<1);
    }
    return crc;
}
static uint16_t table_address(uint16_t slot,uint8_t byte)
{
    return PRESET_TABLE_ADDRESS+2u*slot+(byte>=2 ? PRESET_COUNT*2u : 0u)+(byte&1u);
}
static uint8_t pair_matches(uint16_t slot)
{
    uint8_t i;
    for(i=0;i<4;++i)
        if(eeprom_read_byte(ee(table_address(slot,i)))!=record[i+2u]) return 0;
    return 1;
}
static uint8_t recover_save(void)
{
    uint8_t marker=eeprom_read_byte(ee(JOURNAL_MARKER)),i,valid_record;
    uint16_t slot;
    if(!marker) return 1;
    if(marker!=JOURNAL_LEGACY && marker!=JOURNAL_VALID) return 0;
    eeprom_read_block(record,ee(PRESET_JOURNAL_ADDRESS),sizeof record);
    slot=word(record);
    valid_record=word(record+6)==checksum(record,6);
    if(marker==JOURNAL_VALID) {
        /* The old journal never wrote this gap. Only the new marker binds
         * the independent slot copy to the interrupted save. */
        eeprom_read_block(slot_copy,ee(PRESET_SLOT_ADDRESS),sizeof slot_copy);
        if(word(slot_copy+2)==checksum(slot_copy,2)) {
            uint16_t saved_slot=word(slot_copy);
            if(saved_slot>=PRESET_COUNT || (valid_record && saved_slot!=slot)) return 0;
            if(!valid_record) {
                slot=saved_slot;
                put_word(record,slot);
                /* Repair a damaged index only if it restores the original
                 * CRC. Otherwise empty this one pair for a fresh local Save. */
                if(word(record+6)!=checksum(record,6)) memset(record+2,0xff,4);
                valid_record=1;
            }
        }
    }
    /* With no trustworthy slot, preserve the evidence for service. */
    if(!valid_record || slot>=PRESET_COUNT) return 0;
    for(i=0;i<4;++i) eeprom_update_byte(ee(table_address(slot,i)),record[i+2u]);
    if(!pair_matches(slot)) return 0;
    tune_table[slot]=word(record+2); load_table[slot]=word(record+4);
    eeprom_update_byte(ee(JOURNAL_MARKER),0);
    return !eeprom_read_byte(ee(JOURNAL_MARKER));
}
static void read_table(void)
{
    eeprom_read_block(tune_table,ee(PRESET_TABLE_ADDRESS),sizeof tune_table);
    eeprom_read_block(load_table,ee(PRESET_TABLE_ADDRESS+sizeof tune_table),sizeof load_table);
}
/* An interrupted legacy copy can leave just the TUNE half programmed.
 * A zero-filled pair cannot position either capacitor. Preserve any other
 * complete pair in an unmarked table, even outside today's calibration. */
static uint8_t has_pair(const uint16_t *tune,const uint16_t *load,uint16_t count)
{
    uint16_t i;
    for(i=0;i<count;++i)
        if(tune[i]!=0xffffu && load[i]!=0xffffu && (tune[i] || load[i])) return 1;
    return 0;
}
static void copy_legacy_presets(void)
{
    uint16_t old_tune[PRESET_BANDS*PRESET_SEGMENTS],old_load[PRESET_BANDS*PRESET_SEGMENTS];
    uint16_t slot;
    uint8_t i;
    eeprom_read_block(old_tune,ee(PRESET_OLD_ADDRESS),sizeof old_tune);
    eeprom_read_block(old_load,ee(PRESET_OLD_ADDRESS+sizeof old_tune),sizeof old_load);
    /* With no source pair, leave partial data available for recovery. */
    if(!has_pair(old_tune,old_load,PRESET_BANDS*PRESET_SEGMENTS)) return;
    for(i=0;i<sizeof format_magic;++i)
        eeprom_update_byte(ee(PRESET_FORMAT_ADDRESS+i),format_magic[i]);
    /* Commit the migration intent BEFORE touching the expanded table.
     * A restart during the copy resumes from the preserved original. */
    eeprom_update_byte(ee(PRESET_FORMAT_ADDRESS+4u),FORMAT_COPYING);
    for(slot=0;slot<PRESET_COUNT;++slot) {
        uint8_t bytes[4],j;
        tune_table[slot]=old_tune[slot/PRESET_COMBINATIONS];
        load_table[slot]=old_load[slot/PRESET_COMBINATIONS];
        put_word(bytes,tune_table[slot]); put_word(bytes+2,load_table[slot]);
        for(j=0;j<4;++j) eeprom_update_byte(ee(table_address(slot,j)),bytes[j]);
    }
}
void presets_init(void)
{
    uint8_t magic[4],state,known,i;
    fault=0;
    eeprom_read_block(magic,ee(PRESET_FORMAT_ADDRESS),sizeof magic);
    state=eeprom_read_byte(ee(PRESET_FORMAT_ADDRESS+4u));
    known=memcmp(magic,format_magic,sizeof magic)==0;
    read_table();
    if((known && state==FORMAT_COPYING) ||
       ((!known || state!=FORMAT_READY) && !has_pair(tune_table,load_table,PRESET_COUNT))) {
        copy_legacy_presets();
    }
    if(!known || state!=FORMAT_READY) {
        /* A complete unmarked expanded table is adopted in place. */
        eeprom_update_byte(ee(JOURNAL_MARKER),0);
        for(i=0;i<sizeof format_magic;++i)
            eeprom_update_byte(ee(PRESET_FORMAT_ADDRESS+i),format_magic[i]);
        eeprom_update_byte(ee(PRESET_FORMAT_ADDRESS+4u),FORMAT_READY);
    } else fault=!recover_save();
    memset(dirty,0,sizeof dirty); dirty_count=0; phase=0;
}
static uint16_t slot_index(uint8_t band,uint8_t segment,uint8_t combination)
{ return ((uint16_t)band*PRESET_SEGMENTS+segment)*PRESET_COMBINATIONS+combination; }
static uint8_t valid(uint8_t band,uint8_t segment,uint8_t combination)
{ return band<PRESET_BANDS && segment<PRESET_SEGMENTS && combination<PRESET_COMBINATIONS; }
uint8_t presets_get(uint8_t band,uint8_t segment,uint8_t combination,uint16_t *tune,uint16_t *load)
{
    uint16_t slot;
    if(fault || !valid(band,segment,combination) || !tune || !load) return 0;
    slot=slot_index(band,segment,combination); *tune=tune_table[slot]; *load=load_table[slot]; return 1;
}
uint8_t presets_save(uint8_t band,uint8_t segment,uint8_t combination,uint16_t tune,uint16_t load)
{
    uint16_t slot;
    if(fault || !valid(band,segment,combination)) return 0;
    slot=slot_index(band,segment,combination);
    if(tune_table[slot]==tune && load_table[slot]==load) return 1;
    tune_table[slot]=tune; load_table[slot]=load;
    if(!(dirty[slot/8u]&(1u<<(slot%8u)))) { dirty[slot/8u]|=1u<<(slot%8u); ++dirty_count; }
    return 1;
}
uint8_t presets_faulted(void) { return fault; }
uint8_t presets_busy(void) { return !eeprom_is_ready() || (!fault && (phase || dirty_count)); }
void presets_poll(void)
{
    uint16_t address; uint8_t value;
    if(fault || !eeprom_is_ready()) return;
    if(!phase) {
        if(!dirty_count) return;
        if(eeprom_read_byte(ee(JOURNAL_MARKER))) { fault=1; return; }
        for(active_slot=0;active_slot<PRESET_COUNT;++active_slot)
            if(dirty[active_slot/8u]&(1u<<(active_slot%8u))) break;
        dirty[active_slot/8u]&=~(1u<<(active_slot%8u)); --dirty_count;
        put_word(record,active_slot); put_word(record+2,tune_table[active_slot]);
        put_word(record+4,load_table[active_slot]); put_word(record+6,checksum(record,6));
        put_word(slot_copy,active_slot); put_word(slot_copy+2,checksum(slot_copy,2));
        phase=WRITE_RECORD;
    }
    if(phase<WRITE_SLOT) {
        address=PRESET_JOURNAL_ADDRESS+phase-WRITE_RECORD;
        value=record[phase-WRITE_RECORD];
    } else if(phase<COMMIT) {
        address=PRESET_SLOT_ADDRESS+phase-WRITE_SLOT;
        value=slot_copy[phase-WRITE_SLOT];
    } else if(phase==COMMIT) {
        uint8_t check[8];
        eeprom_read_block(check,ee(PRESET_JOURNAL_ADDRESS),sizeof record);
        if(memcmp(check,record,sizeof record)) { fault=1; return; }
        eeprom_read_block(check,ee(PRESET_SLOT_ADDRESS),sizeof slot_copy);
        if(memcmp(check,slot_copy,sizeof slot_copy)) { fault=1; return; }
        address=JOURNAL_MARKER; value=JOURNAL_VALID;
    } else if(phase<CLEAR_MARKER) {
        if(eeprom_read_byte(ee(JOURNAL_MARKER))!=JOURNAL_VALID) { fault=1; return; }
        address=table_address(active_slot,phase-WRITE_PAIR);
        value=record[phase-WRITE_PAIR+2u];
    } else if(phase==CLEAR_MARKER) {
        if(!pair_matches(active_slot)) { fault=1; return; }
        address=JOURNAL_MARKER; value=0;
    } else {
        if(eeprom_read_byte(ee(JOURNAL_MARKER))) fault=1;
        phase=0;
        return;
    }
    /* No EEPROM function below can busy-wait: readiness was checked above. */
    if(eeprom_read_byte(ee(address))!=value) eeprom_write_byte(ee(address),value);
    ++phase;
}
