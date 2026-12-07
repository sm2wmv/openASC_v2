#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include <util/crc16.h>
#include "misc/eeprom.h"

uint8_t EECR;
const Config eeprom_default_cfg = {{9,8,7,6}};
void SIG_EEPROM_READY(void);
uint8_t eeprom_read_byte(const uint8_t *p) { return *p; }
uint16_t eeprom_read_word(const uint16_t *p) {
    const uint8_t *b=(const uint8_t *)p;
    return (uint16_t)(b[0] | ((uint16_t)b[1]<<8));
}
void eeprom_read_block(void *dest,const void *p,size_t n) { memcpy(dest,p,n); }
static unsigned writes;
void eeprom_write_byte(uint8_t *p,uint8_t v) { *p=v; ++writes; }
static void drain(void) {
    unsigned steps=0;
    while (EECR & _BV(EERIE)) { assert(++steps<100); SIG_EEPROM_READY(); }
}
static void verify(const uint8_t *e,const uint8_t *d,size_t n) {
    uint16_t crc=0xffff;
    size_t i;
    assert(!memcmp(e,d,n));
    for(i=0;i<n;++i) crc=_crc_ccitt_update(crc,d[i]);
    assert(e[n]==(uint8_t)crc && e[n+1]==(uint8_t)(crc>>8));
}
int main(void) {
    EepromContext a,b,c;
    uint8_t ea[6]={0},eb[6]={0},ec[6]={0},readback[4];
    uint8_t da[4]={1,2,3,4},db[4]={5,6,7,8},dc[4]={9,10,11,12};
    eeprom_write_data(&a,ea,ea+4,da,4);
    SIG_EEPROM_READY();
    eeprom_write_data(&b,eb,eb+4,db,4);
    eeprom_write_data(&c,ec,ec+4,dc,4);
    db[0]=42;
    eeprom_write_data(&b,eb,eb+4,db,4); /* Coalesce without losing c. */
    eeprom_read_data(&b,readback,4,eb,eb+4,eeprom_default_cfg.data);
    assert(!memcmp(readback,db,4));
    drain(); verify(ea,da,4); verify(eb,db,4); verify(ec,dc,4);
    eeprom_write_data(&a,ea,ea+4,da,4);
    SIG_EEPROM_READY();
    da[0]=99;
    eeprom_write_data(&a,ea,ea+4,da,4); /* Restart partially written active. */
    drain(); verify(ea,da,4);
    writes=0;
    eeprom_write_data(&a,ea,ea+4,da,4); drain(); assert(writes==0);
    eeprom_read_data(&a,readback,4,ea,ea+4,eeprom_default_cfg.data);
    assert(!memcmp(readback,da,4));
    ea[0]^=1;
    eeprom_read_data(&a,readback,4,ea,ea+4,eeprom_default_cfg.data);
    assert(!memcmp(readback,eeprom_default_cfg.data,4));
    eeprom_write_data(&a,ea,ea,NULL,0); drain();
    assert(ea[0]==255 && ea[1]==255);
    puts("peripheral EEPROM: queued CRCs, coalescing, restart, readback and empty writes passed");
    return 0;
}
