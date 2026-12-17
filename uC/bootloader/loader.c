/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "loader.h"
#include "link.h"
#include "update.h"

static fw_update update;
static uint8_t request[FW_MAX],response[FW_REPLY],wire[FW_LINK_MAX];

static void reply(void)
{
    wire[0]=wire[1]=0xfe; wire[2]=FW_COMMAND; wire[3]=FW_REPLY;
    memcpy(wire+4,response,FW_REPLY); wire[4+FW_REPLY]=0xfd;
    send_bytes(BOARD==FW_FRONT,wire,5+FW_REPLY);
}

/* USB requests and all replies use the Configurator envelope. Motherboard
 * requests use the existing internal envelope, with a separate sum byte. */
static uint8_t receive(uint8_t usb,uint8_t internal,uint16_t ticks)
{
    uint16_t start=clock_ticks();
    uint8_t n=0,c,total=0;
    uint8_t extended=0;
    while(read_byte(usb,start,ticks,&c)) {
        if(n<2 && c!=0xfe) { n=0; continue; }
        /* A frame may start just before an idle poll expires. Give its
         * remaining bytes a separate bounded window on the request side. */
        if(!extended && (usb || internal)) { start=clock_ticks(); ticks=2880u; extended=1; }
        wire[n++]=c;
        if(n==3 && !internal && c!=FW_COMMAND) { n=0; continue; }
        if(n==4 && internal && c!=INT_COMM_FIRMWARE) { n=0; continue; }
        if(n==(internal ? 5 : 4)) {
            if(c>(internal ? 2*FW_MAX : FW_MAX)) return 0;
            total=n+1+c;
        }
        if(n==total) return n;
    }
    return 0;
}

#if BOARD == FW_FRONT
static uint8_t relay(uint8_t n)
{
    uint8_t count=fw_link_encode(wire,request,n);
    discard_internal_input();
    send_bytes(0,wire,count);
    count=receive(0,0,50400u);
    if(count==5+FW_REPLY && wire[count-1]==0xfd &&
       fw_matches(wire+4,request,n)) {
        memcpy(response,wire+4,FW_REPLY);
        return response[15];
    }
    fw_reply(response,request,n,FW_LINK_FAILED);
    return FW_LINK_FAILED;
}
#endif

/* A motherboard with no valid image announces recovery on the private link
 * so even a cold start keeps the front USB bridge available. */
static const uint8_t beacon[]={'#','O','A','S','C','!',FW_VERSION};
#if BOARD == FW_FRONT
static uint8_t recovery_pending(void)
{
    uint16_t start=clock_ticks();
    uint8_t n=0,c;
    discard_internal_input();
    while(read_byte(0,start,4320u,&c)) {
        n=c==beacon[n] ? n+1 : 0;
        if(n==sizeof beacon) return 1;
    }
    return 0;
}
#endif

void run_loader(const uint8_t *hello)
{
    uint8_t n=0,idle=0,locked=0;
#if BOARD == FW_FRONT
    uint8_t received=0;
#endif
    if(fw_hello(hello,FW_REQUEST)) {
        n=FW_REQUEST;
        memcpy(request,hello,n);
    }
    if(!n && fw_bootable(BOARD)) {
#if BOARD == FW_FRONT
        if(recovery_pending()) locked=FW_MOTHERBOARD;
        else
#endif
        launch(0);
    } else if(!n) locked=BOARD;
    for(;;) {
        uint8_t result;
        if(!n) {
            uint8_t count=receive(BOARD==FW_FRONT,BOARD==FW_MOTHERBOARD,2880u);
#if BOARD == FW_FRONT
            if(count>=5 && wire[count-1]==0xfd) {
                n=count-5; memcpy(request,wire+4,n);
            }
#else
            n=fw_link_decode(request,wire,count);
            if(locked && !n) send_bytes(0,beacon,sizeof beacon);
#endif
            if(!fw_request_valid(request,n)) {
                n=0;
                if(++idle>=75) {
                    idle=0;
                    if(!locked && fw_bootable(BOARD)) launch(1);
                }
                continue;
            }
        }
        idle=0;
        if(!programming_allowed()) result=FW_UNAVAILABLE;
        else if(locked && request[5]!=locked) result=FW_BUSY;
#if BOARD == FW_FRONT
        else if(request[5]==FW_MOTHERBOARD) {
            if(request[6]==FW_BEGIN && received==FW_MOTHERBOARD) locked=FW_MOTHERBOARD;
            if(request[6]==FW_HELLO || received==FW_MOTHERBOARD) {
                result=relay(n);
                if(result==FW_OK) received=FW_MOTHERBOARD;
                reply();
                if(result==FW_OK && request[6]==FW_FINISH) {
                    if(fw_bootable(BOARD)) launch(1);
                    locked=BOARD; received=0;
                }
                n=0; continue;
            }
            result=FW_SEQUENCE;
        }
#endif
        else {
            result=fw_process(&update,BOARD,request,n);
            if(result==FW_OK) {
#if BOARD == FW_FRONT
                received=BOARD;
#endif
                if(request[6]==FW_BEGIN) locked=BOARD;
            }
        }
        fw_reply(response,request,n,result);
        reply();
        if(result==FW_OK && request[6]==FW_FINISH) launch(1);
        n=0;
    }
}
