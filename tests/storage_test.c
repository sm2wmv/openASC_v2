#include "front_panel/eeprom_m24.h"
#include "front_panel/twi_master.h"
#include "front_panel/ds1307.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[65536], rtc[9], absent, busy, fail_read, fail_write, stuck_busy;
static unsigned calls, polls, page_writes, bytes_written;
uint8_t twi_transfer(uint8_t address, const uint8_t *prefix, uint8_t prefix_size,
                     const uint8_t *tx, uint8_t tx_size, uint8_t *rx, uint8_t rx_size)
{
    unsigned offset;
    ++calls;
    if (absent) return TWI_NO_DEVICE;
    if (address==0x68) {
        if (tx_size) { assert(tx_size==9 && !tx[0]); memcpy(rtc,tx,9); }
        if (rx_size) { assert(prefix_size==1 && !prefix[0] && rx_size==7); memcpy(rx,rtc+1,7); }
        return TWI_OK;
    }
    assert(address==0x50);
    if (!prefix_size) { ++polls; if (stuck_busy) return TWI_NO_DEVICE; if (busy) { --busy; return TWI_NO_DEVICE; } return TWI_OK; }
    assert(prefix_size==2);
    assert(!busy); /* The driver must wait before another transaction. */
    offset=(unsigned)prefix[0]*256+prefix[1];
    if (tx_size) {
        if (fail_write) return TWI_PROTOCOL;
        assert(offset/64==(offset+tx_size-1)/64);
        ++page_writes; bytes_written+=tx_size;
        memcpy(memory+offset,tx,tx_size); busy=2;
    }
    if (rx_size) { if (fail_read) return TWI_PROTOCOL; memcpy(rx,memory+offset,rx_size); }
    return TWI_OK;
}
void twi_retry_delay(void) { }
int main(void)
{
    uint8_t input[600], output[600];
    unsigned i, n;
    for(i=0;i<sizeof input;++i) input[i]=(uint8_t)i;
    assert(eeprom_m24_write_block(63,sizeof input,input)==TWI_OK);
    assert(polls>10);
    assert(eeprom_m24_read_block(63,sizeof output,output)==TWI_OK);
    assert(!memcmp(input,output,sizeof input));
    n=page_writes;
    assert(eeprom_m24_update_block(63,sizeof input,input)==TWI_OK && page_writes==n);
    input[65]^=0x5a;
    bytes_written=0;
    assert(eeprom_m24_update_block(63,sizeof input,input)==TWI_OK && page_writes==n+1 && bytes_written==1 && !busy);
    assert(!memcmp(input,memory+63,sizeof input));
    /* Two changed bytes in a page still need just one write cycle. */
    input[66]^=0x80; input[99]^=0x80; n=page_writes;
    assert(eeprom_m24_update_block(63,sizeof input,input)==TWI_OK && page_writes==n+1);
    assert(!memcmp(input,memory+63,sizeof input));
    /* Exercise every page offset, partial pages, and neighboring bytes. */
    for(i=0;i<64;++i) {
        unsigned start=2048+i, len=130-i;
        memset(memory+2047,0xa5,260); memset(input,0x3c,len); n=page_writes;
        assert(eeprom_m24_update_block(start,len,input)==TWI_OK && page_writes==n+3);
        assert(!memcmp(memory+start,input,len) && memory[start-1]==0xa5 && memory[start+len]==0xa5);
        n=page_writes; assert(eeprom_m24_update_block(start,len,input)==TWI_OK && page_writes==n);
    }
    fail_read=1; n=page_writes;
    assert(eeprom_m24_update_block(2048,130,input)==TWI_PROTOCOL && page_writes==n);
    fail_read=0; fail_write=1;
    assert(eeprom_m24_update_block(2048,130,input)==TWI_PROTOCOL && page_writes==n);
    fail_write=0;
    stuck_busy=1; n=calls;
    assert(eeprom_m24_update_block(2048,130,input)==TWI_NO_DEVICE && calls-n==32);
    stuck_busy=0;
    n=calls;
    assert(eeprom_m24_write_block(65535,2,input)==TWI_INVALID && calls==n);
    assert(eeprom_m24_read_block(65535,2,output)==TWI_INVALID && calls==n);
    assert(eeprom_m24_update_block(65535,2,input)==TWI_INVALID && calls==n);
    assert(eeprom_m24_update_block(0,1,0)==TWI_INVALID && calls==n);
    assert(eeprom_m24_update_block(65535,0,0)==TWI_OK && calls==n);
    input[0]=42;
    assert(eeprom_m24_update_block(65535,1,input)==TWI_OK && memory[65535]==42);
    assert(eeprom_m24_write_byte(65535,42)==TWI_OK);
    assert(eeprom_m24_read_byte(65535)==42);
    absent=1; n=calls;
    assert(eeprom_m24_write_block(0,600,input)==TWI_NO_DEVICE && calls-n==32);
    memset(output,0xff,sizeof output);
    assert(eeprom_m24_read_block(0,600,output)==TWI_NO_DEVICE);
    for(i=0;i<sizeof output;++i) assert(!output[i]);
    absent=0;
    ds1307_init();
    ds1307_set_time((char[]){59,58,23,7,31,12,26});
    assert(rtc[0]==0 && rtc[1]==0x59 && rtc[2]==0x58 && rtc[3]==0x23 && rtc[8]==0);
    n=calls; ds1307_set_time((char[]){60,58,23,7,31,12,26}); assert(n==calls);
    puts("Storage: page updates skip unchanged data, single-byte edits, all page offsets, write completion, I/O failures, address overflow and legacy RTC configuration passed");
    return 0;
}
