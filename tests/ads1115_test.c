#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "powermeter/sensor_unit_v2/ads1115.h"
#include "front_panel/twi_master.h"
static uint8_t channel, ready=1, fail, wrong, bad_rate, high=0x12,low=0x34;
static unsigned reads;
uint8_t twi_transfer(uint8_t address,const uint8_t *prefix,uint8_t pn,const uint8_t *tx,uint8_t tn,uint8_t *rx,uint8_t rn)
{
    assert(address==0x48);
    if(fail) return TWI_TIMEOUT;
    if(tn) {
        assert(!pn && !rn && tn==3 && tx[0]==1 && (tx[1]==0xc3 || tx[1]==0xd3) && tx[2]==0xe3);
        channel=(tx[1]>>4)&1; return 0;
    }
    assert(pn==1 && rn==2); ++reads;
    if(*prefix==1) { rx[0]=(ready ? 0x80 : 0)|0x43|((channel^wrong)<<4); rx[1]=0xe3^bad_rate; }
    else { assert(*prefix==0); rx[0]=high; rx[1]=low; }
    return 0;
}
int main(void)
{
    uint16_t value=99;
    assert(!ads1115_start(2));
    assert(ads1115_start(1)); assert(ads1115_read(1,&value)==ADS1115_READY && value==0x1234 && reads==2);
    ready=0; value=99; reads=0;
    assert(ads1115_read(1,&value)==ADS1115_BUSY && value==99 && reads==1);
    ready=1; wrong=1; assert(ads1115_read(1,&value)==ADS1115_ERROR && value==99); wrong=0;
    bad_rate=1; assert(ads1115_read(1,&value)==ADS1115_ERROR && value==99); bad_rate=0;
    fail=1; assert(!ads1115_start(0) && ads1115_read(1,&value)==ADS1115_ERROR && value==99); fail=0;
    assert(ads1115_start(0)); high=0xff; assert(ads1115_read(0,&value)==ADS1115_READY && value==0);
    high=0x7f; low=0xff; assert(ads1115_read(0,&value)==ADS1115_READY && value==32767);
    puts("ADS1115: channel selection, ready checks, signed samples and bus failure handling passed");
    return 0;
}
