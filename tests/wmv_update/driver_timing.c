/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host timing model for a single or group Driver V2 transfer. Use a real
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
static uint8_t input[FW_MB_BOOT+256];
/* AVR flash callbacks run synchronously inside one board's loader. Each
 * follower owns independent flash, page bitmap and lifecycle state. */
typedef struct {
    gi_loader loader;
    uint8_t flash[FW_MB_BOOT];
    unsigned writes,boot,running,settled;
} driver;
static driver boards[16],*active;
static uint32_t targets,ready,verified[FW_MB_BOOT/FW_PAGE];
static unsigned group,loss,missed_piece,missed_reply;
static gw_state gw;
static unsigned slots,panel,target,count,work_ticks,poll_ticks,usb_latency;
static unsigned fragments,commits,holds,started,first,finish;
static unsigned next_tick=TICK,next_byte,sender,length,pos,tx_ready,poll_due;
static uint8_t frame[WMV_FRAME_MAX],roster[GW_ROSTER];
typedef struct {
    wmv_bus bus;
    uint8_t family;
    driver *selected;
    unsigned reply_due,online,ping;
    wmv_message reply;
} node;
static node station[256];

uint8_t flash_read(uint32_t address)
{
    assert(address<FW_MB_BOOT);
    return active ? active->flash[address] : input[FW_HEADER+address];
}
uint8_t flash_page(uint32_t address,const uint8_t *page)
{
    assert(active && active->boot && address<=FW_MB_BOOT-FW_PAGE && !(address%FW_PAGE));
    /* The initial manifest invalidation precedes sequential page writes.
     * A lost page result must never cause a duplicate erase. */
    if(address!=fw_limit(FW_DRIVER_V2)) assert(active->writes==1+address/FW_PAGE);
    memcpy(active->flash+address,page,FW_PAGE);
    ++active->writes;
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
    if(m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE) {
        unsigned page=gw_index(m->data+4);
        assert(m->to_addr==(group ? 0 : target));
        assert(page<sizeof verified/sizeof *verified && (!page || verified[page-1]==targets));
        if(m->cmd==WMV_FRAGMENT) {
            ++fragments;
            if(!first) first=now;
        } else ++commits;
    }
    if(m->cmd==WMV_RESTORE || m->cmd==WMV_RELEASE_ALL) assert(ready==targets);
    if(m->cmd==WMV_HOLD_ALL) ++holds;
    return 1;
}

/* Model BusUpdate::receive, BusUpdate::send and CommClass framing, with
 * one outstanding USB request. Time starts at the first byte of OPEN. */
static uint8_t result[GW_REPLY],op;
static unsigned usb_due;
static void usb(void)
{
    uint8_t p[23+GW_ROSTER]={FW_BUS_VERSION,0,42};
    unsigned bytes=10;
    p[1]=op;
    if(op==GW_OPEN || op==GW_OPEN_GROUP) {
        bytes=(group ? 23 : 20)+count;
        p[6]=target; p[7]=FW_DRIVER_V2;
        memcpy(p+8,input+8,8);
        if(group) gw_set_mask(p+16,targets);
        memcpy(p+(group ? 19 : 16),roster,count);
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
    assert(result[2]==target && result[3]==FW_DRIVER_V2 && fw_get(result+4)==42 && result[11]==count);
    if(group && result[1]!=GW_DONE) assert(fw_get(result+20)==targets);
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
    assert(wmv_init(&d->bus,d->bus.address,d->bus.address==1,slots));
    /* A restarted loader samples the idle bus before its first forced SYNC. */
    if(d->bus.master) d->bus.idle_ticks=0;
    assert(wmv_hold_begin(&d->bus,gw.saved.id));
}
static void peer(unsigned addr,const wmv_message *m)
{
    node *d=&station[addr];
    driver *board=d->selected;
    wmv_update_scope id=gw.saved.id;
    wmv_message reply={0};
    unsigned delay=0,cmd=0;
    if(m->from_addr!=panel || d->reply_due || !d->bus.synchronized) return;
    if(board && board->boot) {
        uint8_t action;
        /* Drop exactly one piece at the first follower. All others receive
         * it and may already have programmed the page when it is resent. */
        if(loss && !missed_piece && addr==roster[1] && m->cmd==WMV_FRAGMENT &&
           gw_index(m->data+4)==0 && m->data[6]==9) {
            missed_piece=1;
            return;
        }
        id.target=addr;
        active=board;
        action=gi_process(&board->loader,id,m,&reply);
        active=NULL;
        if(action==GI_LAUNCH) {
            board->boot=0; board->running=1;
            restart(d,250); /* driver_unit_v2/main.c startup */
            return;
        }
        if(action!=GI_REPLY) return;
        if(m->cmd==WMV_COMMIT_PAGE || m->cmd==WMV_BEGIN_IMAGE || m->cmd==WMV_FINISH_IMAGE)
            delay=12; /* Same flash stall as simulation.c. */
    } else if(m->cmd==WMV_DISCOVER || m->cmd==WMV_GROUP_PROBE) {
        assert(m->cmd==WMV_DISCOVER || group || target==1);
        reply.from_addr=addr; reply.to_addr=panel; reply.cmd=WMV_UNIT_INFO;
        reply.length=4+SCAN_RECORD;
        fw_put(reply.data,fw_get(m->data));
        reply.data[4]=addr;
        reply.data[5]=d->family;
        reply.data[6]=d->family==DEVICE_ID_MAINBOX ? FW_FRONT : FW_DRIVER_V2;
        reply.data[7]=UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE|(addr==1 ? UNIT_MASTER : 0);
        if(m->cmd==WMV_GROUP_PROBE)
            reply.data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED|
                (d->family==DEVICE_ID_MAINBOX ? 0 : UNIT_GROUP_LOADER|(addr==1 ? UNIT_GROUP_MASTER : 0));
    } else if(m->cmd==WMV_HOLD_ALL) {
        assert(group ? gi_group_hold_valid(m) : gi_control_valid(m));
        assert(m->data[1]==target && fw_get(m->data+2)==id.session);
        if(group) assert(m->data[6]==FW_DRIVER_V2 && gw_mask(m->data+7)==targets);
        if(group ? gi_group_selected(m,addr) : addr==target) {
            assert(addr>=1 && addr<=15 && d->family==DEVICE_ID_DRIVER_POS);
            d->selected=&boards[addr];
        }
        assert(wmv_hold_begin(&d->bus,id));
        cmd=WMV_HELD;
    } else if(m->cmd==WMV_RESTORE) {
        if(board) {
            assert(board->running);
            if(!board->settled) board->settled=now+ms(200);
            if(now<board->settled) return;
        }
        cmd=WMV_REPLAYED;
    } else if(m->cmd==WMV_RELEASE_ALL) {
        if(d->bus.hold.session && !wmv_hold_end(&d->bus,id)) return;
        cmd=WMV_RELEASED;
    } else if(board && m->to_addr==addr && m->cmd==WMV_IDENTIFY) cmd=WMV_IDENTIFIED;
    else if(board && m->to_addr==addr && !board->running && m->cmd==WMV_ENTER_BOOT) {
        board->boot=1;
        board->loader.group=group;
        restart(d,15);
        return;
    } else if(board && m->to_addr==addr && board->running && m->cmd==WMV_RUN_IMAGE) {
        id.target=addr;
        gi_app_ready(&reply,id,board->flash+fw_limit(FW_DRIVER_V2));
    } else return;
    if(cmd) {
        id.target=addr;
        gi_reply(&reply,id,cmd,cmd==WMV_IDENTIFIED ? FW_DRIVER_V2 : target);
    }
    d->reply=reply;
    d->reply_due=now+ms(delay);
}

/* Track each page confirmation independently of the gateway. */
static void panel_receive(const wmv_message *m)
{
    if(m->cmd==WMV_PAGE_RESULT) {
        unsigned page=gw_index(m->data+4);
        assert(m->to_addr==panel && station[m->from_addr].selected && m->length==15);
        assert(page<gw_chunks(gw.size)/8 && fw_get(m->data+11)==fw_crc(m->data,11));
        if(m->data[6]==WRITTEN) {
            assert(fw_get(m->data+7)==fw_crc(input+FW_HEADER+page*FW_PAGE,FW_PAGE));
            if(loss && !missed_reply && m->from_addr==roster[group ? 2 : 1] && page==1) {
                missed_reply=1;
                return;
            }
            verified[page]|=gw_profile_bit(FW_DRIVER_V2,m->from_addr);
        }
    }
    if(m->cmd==WMV_APP_READY) {
        assert(station[m->from_addr].selected && m->length==15 && fw_get(m->data+7)==gw.crc);
        assert(gw_index(m->data+5)==gw.size/2 && fw_get(m->data+11)==gi_crc(m));
        ready|=gw_profile_bit(FW_DRIVER_V2,m->from_addr);
    }
    gw_receive(&gw,m,clock_ms());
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
            if(addr==panel) panel_receive(&m);
            else peer(addr,&m);
        }
        /* ENTER_BOOT and RUN_IMAGE can restart the node in peer(). Sending
         * before it comes online would drop the master's own SYNC echo. */
        if(now<d->online) continue;
        if(addr==panel && now>=poll_due) {
            gw_poll(&gw,clock_ms(),slots);
            poll_due=now+poll_ticks*TICK;
            if(gw.phase==GW_FINISH && !finish) finish=now;
        }
        if(d->reply_due && d->reply_due<=now) {
            assert(wmv_send(b,&d->reply)==WMV_OK);
            d->reply_due=0;
        }
        if(now>=d->ping && b->synchronized && !(d->selected && d->selected->boot)) {
            wmv_message ping={addr,0,0,0,BUS_CMD_PING,1,{0}};
            ping.data[0]=d->family;
            if(d->family==DEVICE_ID_MAINBOX) ping.length=5;
            assert(wmv_send(b,&ping)==WMV_OK);
            d->ping=now+ms(BUS_DEVICE_STATUS_MESSAGE_INTERVAL);
        }
        if(addr==panel && now<tx_ready) continue;
        if(b->master && !b->synchronized && b->idle_ticks<5) continue;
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
        assert(now>=station[sender].online);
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

static void add_node(unsigned address,unsigned is_panel)
{
    if(count==GW_ROSTER || address>=slots || station[address].bus.address) {
        fprintf(stderr,"Invalid roster at address %u.\n",address);
        exit(2);
    }
    node *d=&station[address];
    roster[count]=address;
    d->family=is_panel ? DEVICE_ID_MAINBOX : DEVICE_ID_DRIVER_POS;
    assert(wmv_init(&d->bus,address,address==1,slots));
    d->ping=ms(250+47*count);
    ++count;
}
static void add_targets(const char *arg)
{
    char *end;
    do {
        unsigned long addr=strtoul(arg,&end,10);
        if(addr<1 || addr>15 || (*end && (*end!=',' || !group))) {
            fprintf(stderr,"Driver targets must be addresses 1 to 15.\n");
            exit(2);
        }
        add_node(addr,0);
        targets|=gw_profile_bit(FW_DRIVER_V2,addr);
        arg=end+1;
    } while(*end);
    if(group && !gw_group_valid(FW_DRIVER_V2,targets)) {
        fprintf(stderr,"A group requires at least two Driver V2 boards.\n");
        exit(2);
    }
    target=group ? GW_GROUP_TARGET : roster[1];
}
#ifdef DRIVER_TIMING_TEST
/* A partial final page exercises FF padding. No AVR toolchain is required. */
static void fixture(void)
{
    const unsigned size=770;
    uint8_t *app=input+FW_HEADER;
    uint32_t i,crc;
    memcpy(input,"OASC",4);
    input[4]=FW_VERSION; input[5]=FW_DRIVER_V2; input[6]=FW_BUS_VERSION; input[7]=0;
    fw_put(input+8,size);
    for(i=0;i<size;++i) app[i]=(uint8_t)(i^23);
    memcpy(app,"\x0c\x94\x02\x00",4);
    memcpy(app+32,GW_GROUP_MAGIC,6); app[38]=1; app[39]=FW_DRIVER_V2;
    memcpy(app+40,GW_MASTER_MAGIC,6);
    crc=~fw_crc(input,12);
    for(i=0;i<size;++i) crc=fw_crc_byte(crc,app[i]);
    fw_put(input+12,~crc);
}
#endif
int main(int argc,char **argv)
{
    unsigned i,size=0,pages;
    const char *prog=argv[0];
    memset(input,0xff,sizeof input);
#ifdef DRIVER_TIMING_TEST
#ifdef TEST_MASTER_DRIVER
    char *example[]={argv[0],"--group","--loss","fixture","25","1","4","0","4","1,2","10"};
#else
    char *example[]={argv[0],"--group","--loss","fixture","25","1","4","0","7",
                     "3,4,5,6,11,12","1","P8","P9","P10","14"};
#endif
    if(argc==1) {
        argv=example; argc=sizeof example/sizeof *example;
        fixture();
        size=FW_HEADER+fw_get(input+8);
    }
#endif
    while(argc>1) {
        if(!strcmp(argv[1],"--group")) group=1;
        else if(!strcmp(argv[1],"--loss")) loss=1;
        else break;
        --argc; ++argv;
    }
    if(argc<8 || argc>6+GW_ROSTER) {
        fprintf(stderr,"Usage: %s [--group] [--loss] driver_unit_v2.ascfw slots work_ticks "
                "poll_ticks usb_extra_ms panel target[,target...] [peers incl. master 1]\n",prog);
        return 2;
    }
    if(!size) {
        FILE *f=fopen(argv[1],"rb");
        if(!f) { perror(argv[1]); return 2; }
        size=fread(input,1,sizeof input,f);
        if(ferror(f)) size=0;
        fclose(f);
    }
    if(size<FW_HEADER+6 || fw_get(input+8)!=size-FW_HEADER ||
       !fw_header_valid(input,FW_DRIVER_V2) || !fw_verify_image(input) ||
       (group && !gw_group_image(input,size))) {
        fprintf(stderr,"Expected a valid %sDriver V2 bus .ascfw file.\n",group ? "group-capable " : "");
        return 2;
    }
    size-=FW_HEADER;
    pages=(size+FW_PAGE-1)/FW_PAGE;
    if(loss && pages<2) { fprintf(stderr,"--loss requires at least two pages.\n"); return 2; }
    slots=number(argv[2],3,255); work_ticks=number(argv[3],0,100);
    poll_ticks=number(argv[4],1,100); usb_latency=number(argv[5],0,1000);
    panel=number(argv[6],1,slots-1);
    add_node(panel,1);
    add_targets(argv[7]);
    if((targets&GW_DRIVER_MASTER) && slots!=DEF_NR_DEVICES) {
        fprintf(stderr,"The Driver V2 SYNC master uses %u slots.\n",DEF_NR_DEVICES);
        return 2;
    }
    for(i=8;i<(unsigned)argc;++i) {
        const char *arg=argv[i];
        unsigned a=number(arg+(*arg=='P'),1,slots-1);
        add_node(a,*arg=='P' || a>15);
    }
    if(!station[1].bus.address) {
        fprintf(stderr,"Include address 1 for the simulated SYNC master.\n");
        return 2;
    }
    for(i=1;i<=15;++i) memset(boards[i].flash,0xff,FW_MB_BOOT);
    op=group ? GW_OPEN_GROUP : GW_OPEN;
    started=ms(100);
    usb_due=started+((group ? 23 : 20)+count+PREFIX)*USB_BYTE;
    while(result[1]!=GW_DONE && now<1200*SECOND) {
        if(length && next_byte<=next_tick) receive_byte();
        else tick();
    }
    assert(result[1]==GW_DONE && fw_get(result+20)==fw_get(input+12) && !gw.saved.checkpoint);
    assert(result[12]==count && !result[15] && ready==targets);
    assert(missed_piece==loss && missed_reply==loss);
    for(i=0;i<count;++i) assert(!station[roster[i]].bus.hold.session);
    for(i=0;i<pages;++i) assert(verified[i]==targets);
    for(i=1;i<=15;++i) {
        active=&boards[i];
        if(!(targets&gw_profile_bit(FW_DRIVER_V2,i))) {
            assert(!station[i].selected && !active->writes && !active->boot && !active->running);
            continue;
        }
        assert(active->running && active->settled && active->writes==pages+2 && fw_bootable(FW_DRIVER_V2));
        assert(!memcmp(active->flash,input+FW_HEADER,size));
    }
    if(loss) printf("lost_fragments=%u lost_results=%u ",missed_piece,missed_reply);
    printf("slots=%u nodes=%u target=%s work=%u poll=%u usb=%u ms bytes=%u pages=%u "
           "fragments=%u commits=%u holds=%u before=%.2fs transfer=%.2fs after=%.2fs total=%.2fs\n",
           slots,count,argv[7],work_ticks,poll_ticks,usb_latency,size,pages,fragments,commits,holds,
           (first-started)/(double)SECOND,(finish-first)/(double)SECOND,(usb_due-finish)/(double)SECOND,
           (usb_due-started)/(double)SECOND);
    return 0;
}
