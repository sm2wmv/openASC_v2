/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bootloader/update.h"
#include "bootloader/link.h"
#include "serial_link.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t flash[FW_FRONT_BOOT],image[FW_FRONT_BOOT],header[FW_HEADER],p[FW_MAX];
static uint8_t board,fail_next;
static uint32_t writes;
static fw_update state;

uint8_t flash_read(uint32_t address)
{
    assert(address<fw_limit(board)+FW_PAGE);
    return flash[address];
}
uint8_t flash_page(uint32_t address,const uint8_t *bytes)
{
    assert(address%FW_PAGE==0 && address<=fw_limit(board));
    ++writes;
    if(fail_next) { fail_next=0; memset(flash+address,0,17); return 0; }
    memcpy(flash+address,bytes,FW_PAGE);
    return 1;
}
static uint8_t packet(uint8_t op,uint32_t offset,const uint8_t *body,uint8_t count)
{
    memcpy(p,header,6); p[6]=op; fw_put(p+7,offset);
    if(count) memcpy(p+11,body,count);
    fw_put(p+11+count,fw_crc(p,11+count));
    return FW_REQUEST+count;
}
static uint8_t process(uint8_t op,uint32_t offset,const uint8_t *body,uint8_t count)
{
    uint8_t n=packet(op,offset,body,count),wire[FW_LINK_MAX],decoded[FW_MAX];
    uint8_t len=fw_link_encode(wire,p,n);
    assert(fw_link_decode(decoded,wire,len)==n && !memcmp(decoded,p,n));
    if(op!=FW_HELLO) {
        uint8_t i;
        for(i=5;i<len-1;i++) assert(wire[i]!=0xfe);
    }
    wire[2]^=1; assert(!fw_link_decode(decoded,wire,len));
    return fw_process(&state,board,p,n);
}
static void prepare(uint8_t target,uint32_t size)
{
    uint32_t i,crc;
    board=target;
    memset(&state,0,sizeof state);
    memset(flash,0xff,sizeof flash);
    writes=0;
    for(i=0;i<size;i++) image[i]=(uint8_t)(i^(i>>8)^(i>>16));
    image[0]=0x0c; image[1]=0x94; image[2]=2; image[3]=0;
    image[37]=image[38]=0xfe; image[39]=0xfd;
    memcpy(header,"OASC",4); header[4]=FW_VERSION; header[5]=target;
    fw_put(header+8,size);
    crc=~fw_crc(header,12);
    for(i=0;i<size;i++) crc=fw_crc_byte(crc,image[i]);
    fw_put(header+12,~crc);
}
static void begin(void)
{
    uint32_t crc=fw_get(header+12);
    assert(process(FW_HELLO,crc,0,0)==FW_OK);
    assert(process(FW_BEGIN,crc,header,FW_HEADER)==FW_OK);
    assert(!fw_bootable(board));
}
static void transfer(uint32_t length)
{
    uint32_t off;
    for(off=0;off<length;off+=FW_CHUNK) {
        uint8_t count=length-off<FW_CHUNK ? (uint8_t)(length-off) : FW_CHUNK;
        assert(process(FW_DATA,off,image+off,count)==FW_OK);
    }
}
static void roundtrip(uint8_t target,uint32_t size)
{
    uint32_t i;
    prepare(target,size);
    assert(!fw_bootable(target));
    begin(); transfer(size);
    assert(!fw_bootable(target));
    assert(process(FW_FINISH,fw_get(header+12)^1,0,0)==FW_SEQUENCE);
    assert(process(FW_FINISH,fw_get(header+12),0,0)==FW_OK);
    assert(fw_bootable(target) && !memcmp(flash,image,size));
    assert(!memcmp(flash+fw_limit(board),header,FW_HEADER));
    for(i=size;i%FW_PAGE;i++) assert(flash[i]==0xff);
    assert(writes==2+(size+FW_PAGE-1)/FW_PAGE);
    assert(process(FW_DATA,0,image,FW_CHUNK)==FW_SEQUENCE);
    flash[size-1]^=1; assert(!fw_bootable(target));
    flash[size-1]^=1; assert(fw_bootable(target));
    begin(); transfer(256);
    /* Power lost after replacing the first page. A late FINISH cannot commit. */
    memset(&state,0,sizeof state);
    assert(!fw_bootable(target));
    assert(process(FW_FINISH,fw_get(header+12),0,0)==FW_SEQUENCE);
    begin(); transfer(size);
    assert(process(FW_FINISH,fw_get(header+12),0,0)==FW_OK && fw_bootable(target));
}
static void malformed(void)
{
    uint8_t n,ack[FW_REPLY];
    uint32_t crc;
    prepare(FW_MOTHERBOARD,512); crc=fw_get(header+12);
    n=packet(FW_HELLO,crc,0,0);
    assert(fw_process(&state,FW_FRONT,p,n)==FW_BAD_IMAGE);
    p[7]^=1; assert(fw_process(&state,board,p,n)==FW_BAD_IMAGE);
    assert(process(FW_BEGIN,crc,header,FW_HEADER)!=FW_OK && !writes);
    assert(process(FW_HELLO,crc,0,0)==FW_OK);
    fw_reply(ack,p,n,FW_OK); assert(fw_matches(ack,p,n));
    ack[15]^=1; assert(!fw_matches(ack,p,n));
    fw_put(header+8,fw_limit(board)+2);
    assert(process(FW_BEGIN,crc,header,FW_HEADER)==FW_BAD_IMAGE && !writes);
    fw_put(header+8,0xffffffffUL);
    assert(process(FW_BEGIN,crc,header,FW_HEADER)==FW_BAD_IMAGE && !writes);
    fw_put(header+8,512);
    assert(process(FW_BEGIN,crc+1,header,FW_HEADER)==FW_BAD_IMAGE && !writes);
    fail_next=1; assert(process(FW_BEGIN,crc,header,FW_HEADER)==FW_WRITE_FAILED);
    begin();
    assert(process(FW_DATA,0xffffffffUL,image,32)==FW_SEQUENCE);
    assert(process(FW_DATA,0,image,31)==FW_SEQUENCE);
    assert(process(FW_DATA,32,image,32)==FW_SEQUENCE);
    assert(process(FW_FINISH,0,0,0)==FW_SEQUENCE);
    transfer(224); fail_next=1;
    assert(process(FW_DATA,224,image+224,32)==FW_WRITE_FAILED);
    assert(process(FW_DATA,256,image+256,32)==FW_SEQUENCE && !fw_bootable(board));
    begin(); transfer(512); flash[293]^=1;
    assert(process(FW_FINISH,crc,0,0)==FW_VERIFY_FAILED && !fw_bootable(board));
    begin(); transfer(512); fail_next=1;
    assert(process(FW_FINISH,crc,0,0)==FW_WRITE_FAILED && !fw_bootable(board));
}
static void internal_entry(void)
{
    serial_link link;
    sl_message tx[2],rx[2],message;
    uint8_t wire[FW_LINK_MAX],n,i,len;
    prepare(FW_MOTHERBOARD,512);
    n=packet(FW_HELLO,fw_get(header+12),0,0);
    len=fw_link_encode(wire,p,n);
    sl_init(&link,tx,2,rx,2,15,100,6);
    for(i=0;i<len;i++) sl_rx_byte(&link,wire[i]);
    assert(sl_receive(&link,&message) && message.cmd==INT_COMM_FIRMWARE &&
           fw_hello((uint8_t *)message.data,message.length));
    /* A restarted motherboard must discard an update even if a relay
     * preamble occurs in the application data. */
    n=packet(FW_DATA,32,image+32,32);
    len=fw_link_encode(wire,p,n);
    for(i=0;i<len;i++) sl_rx_byte(&link,wire[i]);
    assert(!sl_receive(&link,&message));
}
int main(void)
{
    assert(fw_crc((const uint8_t *)"123456789",9)==0xcbf43926UL);
    internal_entry(); malformed();
    roundtrip(FW_FRONT,fw_limit(FW_FRONT)); roundtrip(FW_MOTHERBOARD,fw_limit(FW_MOTHERBOARD));
    roundtrip(FW_FRONT,131074); roundtrip(FW_MOTHERBOARD,65538);
    puts("Boot: both flash limits, high addresses, link framing, verification and interruption recovery passed");
    return 0;
}
