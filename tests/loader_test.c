/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the production loader loop with simulated UARTs and flash. */
#include "bootloader/loader.h"
#include "bootloader/link.h"
#include "bootloader/update.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[FW_FRONT_BOOT],*flash=memory;
static uint8_t stream[1024],hello[FW_REQUEST],header[FW_HEADER],image[64];
static uint8_t expected[6][FW_REPLY],allowed=1,timeout_once;
static unsigned size,pos,expected_count,replies,beacons,launch_setup;
static jmp_buf reset;
#if BOARD == FW_FRONT
static uint8_t motherboard[FW_MB_BOOT],input[FW_REPLY+5],have,next,beacon_due,legacy;
static fw_update remote;
#endif

uint8_t flash_read(uint32_t address) { return flash[address]; }
uint8_t flash_page(uint32_t address,const uint8_t *page)
{ memcpy(flash+address,page,FW_PAGE); return 1; }
void launch(uint8_t setup) { launch_setup=setup; longjmp(reset,1); }
uint16_t clock_ticks(void) { return 0; }
uint8_t programming_allowed(void) { return allowed; }
void discard_internal_input(void) {}
uint8_t read_byte(uint8_t usb,uint16_t start,uint16_t ticks,uint8_t *out)
{
    (void)start; (void)ticks;
#if BOARD == FW_FRONT
    if(!usb) {
        if(beacon_due) {
            memcpy(input,"#OASC!\x01",7); have=7; next=0; beacon_due=0;
        }
        if(next>=have) return 0;
        *out=input[next++]; return 1;
    }
#else
    assert(!usb);
#endif
    if(timeout_once) { timeout_once=0; return 0; }
    if(pos==size) return 0;
    *out=stream[pos++]; return 1;
}
void send_bytes(uint8_t usb,const uint8_t *p,uint8_t n)
{
#if BOARD == FW_FRONT
    if(!usb) {
        uint8_t decoded[FW_MAX],len=fw_link_decode(decoded,p,n),status;
        assert(len && decoded[5]==FW_MOTHERBOARD);
        next=0;
        if(legacy) {
            memcpy(input,"\xfe\xfe\xfa\xfa\x00\xfd",6); have=6; return;
        }
        flash=motherboard;
        status=fw_process(&remote,FW_MOTHERBOARD,decoded,len);
        flash=memory;
        input[0]=input[1]=0xfe; input[2]=FW_COMMAND; input[3]=FW_REPLY;
        fw_reply(input+4,decoded,len,status);
        input[4+FW_REPLY]=0xfd; have=sizeof input;
        return;
    }
#else
    assert(!usb);
    if(n==7 && !memcmp(p,"#OASC!\x01",7)) { ++beacons; return; }
#endif
    assert(n==5+FW_REPLY && p[0]==0xfe && p[1]==0xfe && p[2]==FW_COMMAND &&
           p[3]==FW_REPLY && p[n-1]==0xfd && replies<expected_count);
    assert(!memcmp(p+4,expected[replies++],FW_REPLY));
}
static void prepare(uint8_t target)
{
    uint8_t i;
    uint32_t crc;
    memset(hello,0,sizeof hello); size=pos=expected_count=replies=0;
    memcpy(header,"OASC",4); header[4]=FW_VERSION; header[5]=target;
    fw_put(header+8,sizeof image); crc=~fw_crc(header,12);
    for(i=0;i<sizeof image;i++)
        image[i]=i==19 || i==20 ? 0xfe : i;
    memcpy(image,"\x0c\x94\x02\x00",4);
    for(i=0;i<sizeof image;i++) {
        crc=fw_crc_byte(crc,image[i]);
    }
    fw_put(header+12,~crc);
}
static void add(uint8_t op,uint32_t offset,uint8_t via_reset,uint8_t status)
{
    uint8_t packet[FW_MAX],n=FW_REQUEST;
    memcpy(packet,header,6); packet[6]=op; fw_put(packet+7,offset);
    if(op==FW_BEGIN) { memcpy(packet+11,header,FW_HEADER); n+=FW_HEADER; }
    if(op==FW_DATA) { memcpy(packet+11,image+offset,FW_CHUNK); n+=FW_CHUNK; }
    fw_put(packet+n-4,fw_crc(packet,n-4));
    fw_reply(expected[expected_count++],packet,n,status);
    if(via_reset) { assert(n==FW_REQUEST); memcpy(hello,packet,n); return; }
#if BOARD == FW_FRONT
    stream[size++]=0xfe; stream[size++]=0xfe; stream[size++]=FW_COMMAND; stream[size++]=n;
    memcpy(stream+size,packet,n); size+=n; stream[size++]=0xfd;
#else
    size+=fw_link_encode(stream+size,packet,n);
#endif
}
static void boot(uint8_t setup)
{
    if(!setjmp(reset)) run_loader(hello);
    assert(pos==size && launch_setup==setup && replies==expected_count && fw_bootable(BOARD));
}
static void upload(uint8_t via_reset)
{
    add(FW_HELLO,fw_get(header+12),via_reset,FW_OK);
    add(FW_BEGIN,fw_get(header+12),0,FW_OK);
    add(FW_DATA,0,0,FW_OK); add(FW_DATA,32,0,FW_OK);
    add(FW_FINISH,fw_get(header+12),0,FW_OK); boot(1);
}
int main(void)
{
    /* Cold boot without a committed image waits for repair, even on timeout. */
    prepare(BOARD); timeout_once=1; upload(0);
    if(BOARD==FW_MOTHERBOARD) assert(beacons==1);
    prepare(BOARD); boot(0);
    prepare(BOARD); upload(1);
    prepare(BOARD); allowed=0;
    add(FW_HELLO,0,1,FW_UNAVAILABLE); boot(1); allowed=1;
#if BOARD == FW_FRONT
    /* A legacy application ACK is not evidence that an updater is present. */
    prepare(FW_MOTHERBOARD); legacy=1;
    add(FW_HELLO,0,1,FW_LINK_FAILED); boot(1); legacy=0;
    prepare(FW_MOTHERBOARD); upload(1);
    /* Power was removed during a motherboard update. A healthy front panel
     * must stay in the bridge and refuse a different target until repaired. */
    memset(motherboard,0xff,sizeof motherboard); beacon_due=1;
    prepare(FW_FRONT); add(FW_HELLO,0,0,FW_BUSY);
    header[5]=FW_MOTHERBOARD;
    {
        uint32_t crc=~fw_crc(header,12);
        unsigned i;
        for(i=0;i<sizeof image;i++) crc=fw_crc_byte(crc,image[i]);
        fw_put(header+12,~crc);
    }
    upload(0);
    flash=motherboard; assert(fw_bootable(FW_MOTHERBOARD));
#endif
    printf("Loader %u: serial requests, handoff, cold boot, fuse rejection and recovery passed\n",(unsigned)BOARD);
    return 0;
}
