#ifndef FINNPA_EEPROM_MOCK_H
#define FINNPA_EEPROM_MOCK_H
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <setjmp.h>
#include <avr/eeprom.h>
static uint8_t ee_bytes[4096],ee_busy;
static unsigned ee_writes,ee_waits,ee_cut;
#ifdef OPENASC_FINNPA_HOLD
static uint8_t ee_drop_write;
#endif
static jmp_buf ee_power_cut;
uint8_t eeprom_is_ready(void) { return !ee_busy; }
uint8_t eeprom_read_byte(const uint8_t *address)
{
    uintptr_t offset=(uintptr_t)address; assert(offset<sizeof ee_bytes);
    if(ee_busy) { ++ee_waits; ee_busy=0; }
    return ee_bytes[offset];
}
void eeprom_read_block(void *destination,const void *address,size_t count)
{
    uintptr_t offset=(uintptr_t)address; assert(offset+count<=sizeof ee_bytes);
    if(ee_busy) { ++ee_waits; ee_busy=0; }
    memcpy(destination,ee_bytes+offset,count);
}
void eeprom_write_byte(uint8_t *address,uint8_t value)
{
    uintptr_t offset=(uintptr_t)address; assert(offset<sizeof ee_bytes);
#ifdef OPENASC_FINNPA_HOLD
    if(ee_drop_write) return;
#endif
    if(ee_busy) ++ee_waits;
    ee_bytes[offset]=value; ee_busy=1; ++ee_writes;
    if(ee_cut && ee_writes==ee_cut) longjmp(ee_power_cut,1);
}
void eeprom_update_byte(uint8_t *address,uint8_t value)
{ if(eeprom_read_byte(address)!=value) eeprom_write_byte(address,value); }
static void ee_reset(void)
{ memset(ee_bytes,255,sizeof ee_bytes); ee_busy=0; ee_writes=ee_waits=ee_cut=0; }
static void ee_word(unsigned address,unsigned value)
{ ee_bytes[address]=(uint8_t)value; ee_bytes[address+1]=(uint8_t)(value>>8); }
static void ee_legacy(void)
{
    unsigned i; ee_reset();
    for(i=0;i<18;++i) { ee_word(1+2*i,300+i); ee_word(37+2*i,600+i); }
}
#endif
