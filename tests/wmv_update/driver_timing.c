/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host timing model for one Driver V2 Configurator transfer. Use a real
 * .ascfw. All clocks share an ideal 14.7456 MHz source. No AVR runs here.
 * Production code handles the gateway, scheduling, CRC, flash protocol and
 * verification. The host, participant applications and delays are modeled.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "front_panel/gateway.h"
#include "bootloader/general_io.h"
#include "bootloader/scan_protocol.h"
#include "wmv_bus/bus_commands.h"
#include "wmv_bus/bus.h"

enum { SECOND=230400, TICK=31, BUS_BYTE=40, USB_BYTE=20, PREFIX=5 };
static uint32_t ms(unsigned n) { return (n*SECOND+999)/1000; }
static uint32_t now;
static uint32_t clock_ms(void) { return (uint32_t)((uint64_t)now*1000/SECOND); }
static uint8_t input[FW_MB_BOOT+256],flash[FW_MB_BOOT];
static gw_state gw;
static gi_loader loader;
static unsigned slots,panel,target,count,work_ticks,poll_ticks,usb_latency;
static unsigned writes,fragments,commits,holds,boot,running,settled,started,first,finish;
static unsigned next_tick=TICK,next_byte,sender,length,pos,tx_ready,poll_due;
static uint8_t frame[WMV_FRAME_MAX],roster[GW_ROSTER];
typedef struct {
    wmv_bus bus;
    uint8_t family;
    unsigned reply_due,online,ping;
    wmv_message reply;
} node;
static node station[256];

uint8_t flash_read(uint32_t address) { assert(address<sizeof flash); return flash[address]; }
uint8_t flash_page(uint32_t address,const uint8_t *page)
{
    assert(address<=sizeof flash-FW_PAGE && !(address%FW_PAGE));
    memcpy(flash+address,page,FW_PAGE);
    ++writes;
    return 1;
}
uint8_t gw_persist(const gw_record *r)
{
    wmv_bus *b=&station[panel].bus;
    if(!r->checkpoint) return wmv_hold_end(b,r->id);
    return wmv_hold_begin(b,r->id);
}
uint8_t gw_local_safe(void) { return 1; }
uint8_t gw_unlisted(const uint8_t *list,uint8_t n) { (void)list; (void)n; return 0; }
uint8_t gw_idle(void)
{
    wmv_bus *b=&station[panel].bus;
    return !b->rx_count && !b->occupied && !b->tx_count && !b->transmitting && !b->reply_count;
}
uint8_t gw_send(const wmv_message *m)
{
    wmv_bus *b=&station[panel].bus;
    if(b->update_gap || wmv_send(b,m)!=WMV_OK) return 0;
    /* Foreground preparation can miss the second Timer2 start in the slot. */
    tx_ready=now+work_ticks*TICK;
    if(m->cmd==WMV_FRAGMENT) {
        ++fragments;
        if(!first) first=now;
    }
    if(m->cmd==WMV_COMMIT_PAGE) ++commits;
    if(m->cmd==WMV_HOLD_ALL) ++holds;
    return 1;
}

/* Model BusUpdate::receive, BusUpdate::send and CommClass framing, with
 * one outstanding USB request. Time starts at the first byte of OPEN. */
static uint8_t result[GW_REPLY],op=GW_OPEN;
static unsigned usb_due;
static void usb(void)
{
    uint8_t p[20+GW_ROSTER]={FW_BUS_VERSION,0,42};
    unsigned bytes=10;
    p[1]=op;
    if(op==GW_OPEN) {
        bytes=20+count;
        p[6]=target; p[7]=FW_DRIVER_V2;
        memcpy(p+8,input+8,8);
        memcpy(p+16,roster,count);
    } else if(op==GW_DATA) {
        uint16_t chunk=gw_index(result+8);
        bytes=44;
        gw_set_index(p+6,chunk);
        memcpy(p+8,input+FW_HEADER+chunk*GW_BLOCK,GW_BLOCK);
    }
    fw_put(p+bytes-4,fw_crc(p,bytes-4));
    gw_request(&gw,panel,slots,clock_ms(),p,bytes,result);
    assert(fw_get(result+16)==fw_get(p+bytes-4) && fw_crc(result,24)==fw_get(result+24));
    if(result[1]==GW_FAILED) {
        fprintf(stderr,"Gateway error %u detail %u at %u ms\n",result[13],result[14],clock_ms());
        exit(1);
    }
    op=result[10] ? GW_DATA : GW_POLL;
    usb_due=now+(GW_REPLY+PREFIX)*USB_BYTE+ms(usb_latency);
    if(result[1]!=GW_DONE) {
        if(op==GW_POLL) usb_due+=ms(result[1]==GW_WRITE ? 20 : 80);
        usb_due+=((op==GW_DATA ? 44 : 10)+PREFIX)*USB_BYTE;
    }
}
static void restart(node *d,unsigned delay)
{
    d->online=now+ms(delay);
    d->ping=d->online+ms(BUS_DEVICE_STATUS_MESSAGE_INTERVAL);
    d->reply_due=0;
    assert(wmv_init(&d->bus,target,0,0));
    assert(wmv_hold_begin(&d->bus,gw.saved.id));
}
static void peer(unsigned addr,const wmv_message *m)
{
    node *d=&station[addr];
    wmv_update_scope id=gw.saved.id;
    wmv_message reply={0};
    unsigned delay=0,cmd=0;
    if(m->from_addr!=panel || d->reply_due || !d->bus.synchronized) return;
    if(addr==target && boot) {
        uint8_t action=gi_process(&loader,id,m,&reply);
        if(action==GI_LAUNCH) {
            assert(fw_bootable(FW_DRIVER_V2));
            boot=0; running=1;
            restart(d,250); /* driver_unit_v2/main.c startup */
            return;
        }
        if(action!=GI_REPLY) return;
        if(m->cmd==WMV_COMMIT_PAGE || m->cmd==WMV_BEGIN_IMAGE || m->cmd==WMV_FINISH_IMAGE)
            delay=12; /* Same flash stall as simulation.c. */
    } else if(m->cmd==WMV_DISCOVER) {
        reply.from_addr=addr; reply.to_addr=panel; reply.cmd=WMV_UNIT_INFO;
        reply.length=4+SCAN_RECORD;
        fw_put(reply.data,id.session);
        reply.data[4]=addr;
        reply.data[5]=d->family;
        reply.data[6]=d->family==DEVICE_ID_MAINBOX ? FW_FRONT : FW_DRIVER_V2;
        reply.data[7]=UNIT_HOLD|UNIT_LOADER|(addr==1 ? UNIT_MASTER : 0);
    } else if(m->cmd==WMV_HOLD_ALL) {
        assert(wmv_hold_begin(&d->bus,id));
        cmd=WMV_HELD;
    } else if(m->cmd==WMV_RESTORE) {
        if(addr==target) {
            assert(running);
            if(!settled) settled=now+ms(200);
            if(now<settled) return;
        }
        cmd=WMV_REPLAYED;
    } else if(m->cmd==WMV_RELEASE_ALL) {
        if(d->bus.hold.session && !wmv_hold_end(&d->bus,id)) return;
        cmd=WMV_RELEASED;
    } else if(addr==target && m->cmd==WMV_IDENTIFY) cmd=WMV_IDENTIFIED;
    else if(addr==target && !running && m->cmd==WMV_ENTER_BOOT) {
        boot=1;
        restart(d,15);
        return;
    } else if(addr==target && running && m->cmd==WMV_RUN_IMAGE) {
        gi_app_ready(&reply,id,flash+fw_limit(FW_DRIVER_V2));
    } else return;
    if(cmd) {
        id.target=addr;
        gi_reply(&reply,id,cmd,cmd==WMV_IDENTIFIED ? FW_DRIVER_V2 : target);
    }
    d->reply=reply;
    d->reply_due=now+ms(delay);
}

static void tick(void)
{
    unsigned i;
    now=next_tick;
    next_tick+=TICK;
    if(now>=usb_due) usb();
    for(i=0;i<count;++i) {
        unsigned addr=roster[i];
        node *d=&station[addr];
        wmv_bus *b=&d->bus;
        wmv_message m;
        uint8_t bytes[WMV_FRAME_MAX],n;
        if(now<d->online) continue;
        wmv_tick(b);
        while(wmv_receive(b,&m)) {
            if(addr==panel) gw_receive(&gw,&m,clock_ms());
            else peer(addr,&m);
        }
        if(addr==panel && now>=poll_due) {
            gw_poll(&gw,clock_ms(),slots);
            poll_due=now+poll_ticks*TICK;
            if(gw.phase==GW_FINISH && !finish) finish=now;
        }
        if(d->reply_due && d->reply_due<=now) {
            assert(wmv_send(b,&d->reply)==WMV_OK);
            d->reply_due=0;
        }
        if(now>=d->ping && b->synchronized && !(addr==target && boot)) {
            wmv_message ping={addr,0,0,0,BUS_CMD_PING,1,{0}};
            ping.data[0]=d->family;
            if(d->family==DEVICE_ID_MAINBOX) ping.length=5;
            assert(wmv_send(b,&ping)==WMV_OK);
            d->ping=now+ms(BUS_DEVICE_STATUS_MESSAGE_INTERVAL);
        }
        if(addr==panel && now<tx_ready) continue;
        n=wmv_next_tx(b,bytes);
        if(!n) continue;
        assert(!length);
        length=n; pos=0; sender=addr; next_byte=now+BUS_BYTE;
        memcpy(frame,bytes,n);
    }
}
static void receive_byte(void)
{
    unsigned i;
    now=next_byte;
    next_byte+=BUS_BYTE;
    for(i=0;i<count;++i) {
        node *d=&station[roster[i]];
        if(now>=d->online && wmv_rx_byte(&d->bus,frame[pos])) next_tick=now+TICK;
    }
    if(++pos==length) {
        wmv_tx_complete(&station[sender].bus);
        length=0;
    }
}

static unsigned number(const char *arg,unsigned lo,unsigned hi)
{
    char *end;
    unsigned long n=strtoul(arg,&end,10);
    if(!*arg || *end || n<lo || n>hi) {
        fprintf(stderr,"Expected a number in %u..%u, got '%s'\n",lo,hi,arg);
        exit(2);
    }
    return (unsigned)n;
}

int main(int argc,char **argv)
{
    unsigned i,size,pages;
    FILE *f;
    if(argc<8 || argc>6+GW_ROSTER) {
        fprintf(stderr,"Usage: %s driver_unit_v2.ascfw slots work_ticks poll_ticks usb_extra_ms panel target [other addresses incl. SYNC master 1]\n",argv[0]);
        return 2;
    }
    f=fopen(argv[1],"rb");
    if(!f) { perror(argv[1]); return 2; }
    memset(input,0xff,sizeof input);
    size=fread(input,1,sizeof input,f);
    if(ferror(f) || size<FW_HEADER+6 || !fw_header_valid(input,FW_DRIVER_V2) ||
       fw_get(input+8)!=size-FW_HEADER) {
        fclose(f);
        fprintf(stderr,"Expected a Driver V2 bus .ascfw file.\n");
        return 2;
    }
    fclose(f);
    size-=FW_HEADER;
    pages=(size+FW_PAGE-1)/FW_PAGE;
    memcpy(flash,input+FW_HEADER,size);
    if(!fw_verify_image(input)) {
        fprintf(stderr,"Incorrect firmware CRC or reset vector.\n");
        return 2;
    }
    memset(flash,0xff,sizeof flash);
    slots=number(argv[2],3,255); work_ticks=number(argv[3],0,100);
    poll_ticks=number(argv[4],1,100); usb_latency=number(argv[5],0,1000);
    panel=number(argv[6],1,slots-1); target=number(argv[7],2,15); count=argc-6;
    for(i=0;i<count;++i) {
        const char *arg=argv[6+i];
        unsigned peer_panel=i>=2 && *arg=='P';
        unsigned a=number(arg+peer_panel,1,slots-1);
        if(station[a].bus.address) {
            fprintf(stderr,"Repeated address %u.\n",a);
            return 2;
        }
        roster[i]=a;
        station[a].family=(a==panel || peer_panel || a>15) ? DEVICE_ID_MAINBOX : DEVICE_ID_DRIVER_POS;
        assert(wmv_init(&station[a].bus,a,a==1,slots));
        station[a].ping=ms(250+47*i);
    }
    if(!station[1].bus.address) {
        fprintf(stderr,"Include address 1 for the simulated SYNC master.\n");
        return 2;
    }
    started=ms(100);
    usb_due=started+(20+count+PREFIX)*USB_BYTE;
    while(result[1]!=GW_DONE && now<1200*SECOND) {
        if(length && next_byte<=next_tick) receive_byte();
        else tick();
    }
    assert(result[1]==GW_DONE && fw_get(result+20)==fw_get(input+12));
    assert(running && !gw.saved.checkpoint && writes==pages+2 && fw_bootable(FW_DRIVER_V2));
    assert(!memcmp(flash,input+FW_HEADER,size));
    printf("slots=%u nodes=%u target=%u work=%u poll=%u usb=%u ms bytes=%u pages=%u "
           "fragments=%u commits=%u holds=%u before=%.2fs transfer=%.2fs after=%.2fs total=%.2fs\n",
           slots,count,target,work_ticks,poll_ticks,usb_latency,size,pages,fragments,commits,holds,
           (first-started)/(double)SECOND,(finish-first)/(double)SECOND,(usb_due-finish)/(double)SECOND,
           (usb_due-started)/(double)SECOND);
    return 0;
}
