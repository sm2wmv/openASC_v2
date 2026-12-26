/* SPDX-License-Identifier: GPL-3.0-or-later
 * Drive the gateway and two independent bootloaders across a mixed restart.
 * A third board with the same profile participates only in the station hold.
 */
#include <assert.h>
#include <stdio.h>
#include "front_panel/gateway.h"
#include "bootloader/general_io.h"
#include "bootloader/scan_protocol.h"

enum { PROFILE=OPENASC_GENERAL_IO, SECOND=PROFILE==FW_GENIO_SJ2W ? 25 : 13,
       SIZE=514, PAGES=(SIZE+FW_PAGE-1)/FW_PAGE };
static const uint8_t addresses[]={12,SECOND,14};
enum { NORMAL, UNLISTED, OLD_PEER, OLD_LOADER, MASTER, BAD_PROFILE, BAD_FAMILY, LOST_ACK, BAD_FLASH, BAD_APP };
static gw_state gw;
static gw_record stored;
static wmv_message pending;
static uint32_t now,targets;
static uint8_t image[FW_HEADER+PAGES*FW_PAGE],out[GW_REPLY],fault,selected;
static struct board {
    gi_loader loader;
    uint8_t flash[FW_MB_BOOT],boot,running;
    unsigned writes;
} boards[2];
static unsigned holds,releases;

uint8_t gw_persist(const gw_record *r) { stored=*r; return 1; }
uint8_t gw_local_safe(void) { return 1; }
uint8_t gw_idle(void) { return 1; }
uint8_t gw_unlisted(const uint8_t *list,uint8_t count) { (void)list; (void)count; return 0; }
uint8_t gw_send(const wmv_message *m)
{
    assert(!pending.cmd && m->from_addr==4 && !m->flags);
    pending=*m;
    return 1;
}
uint8_t flash_read(uint32_t address)
{
    assert(selected<2 && address<FW_MB_BOOT);
    return boards[selected].flash[address];
}
uint8_t flash_page(uint32_t address,const uint8_t *page)
{
    assert(selected<2 && address<=FW_MB_BOOT-FW_PAGE && !(address%FW_PAGE));
    memcpy(boards[selected].flash+address,page,FW_PAGE);
    ++boards[selected].writes;
    return 1;
}
static void probe(uint8_t a,const wmv_message *q)
{
    wmv_message m={0};
    m.from_addr=a; m.to_addr=4; m.cmd=WMV_UNIT_INFO; m.length=4+SCAN_RECORD;
    fw_put(m.data,fw_get(q->data));
    m.data[4]=a;
    m.data[5]=PROFILE==FW_DRIVER_V2 ? (a==12 ? 2 : 3) : PROFILE==FW_GENIO_PA ? 7 : 4;
    m.data[6]=PROFILE;
    m.data[7]=UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
    if(q->cmd==WMV_GROUP_PROBE) m.data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_LOADER;
    if(a==14 && fault==OLD_PEER) m.data[7]&=~UNIT_GROUP_HOLD;
    if(a==SECOND) {
        if(fault==OLD_LOADER) m.data[7]&=~UNIT_GROUP_LOADER;
        if(fault==MASTER) m.data[7]|=UNIT_MASTER;
        if(fault==BAD_PROFILE) m.data[6]=FW_FRONT;
        if(fault==BAD_FAMILY) m.data[5]=1;
    }
    gw_receive(&gw,&m,now);
}
static void tick(void)
{
    wmv_message m,r;
    uint8_t i;
    now+=5;
    gw_poll(&gw,now,26);
    if(!pending.cmd) return;
    m=pending; pending.cmd=0;
    if(m.cmd==WMV_GROUP_PROBE || m.cmd==WMV_DISCOVER) {
        assert(!m.to_addr && !stored.checkpoint);
        for(i=0;i<3;i++) probe(addresses[i],&m);
        if(fault==UNLISTED && m.cmd==WMV_DISCOVER) probe(11,&m);
        return;
    }
    if(m.cmd==WMV_HOLD_ALL || m.cmd==WMV_RESTORE || m.cmd==WMV_RELEASE_ALL) {
        uint8_t response=m.cmd==WMV_HOLD_ALL ? WMV_HELD :
                         m.cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED;
        assert(!m.to_addr && m.data[1]==GW_GROUP_TARGET);
        if(m.cmd==WMV_HOLD_ALL) {
            assert(gi_group_hold_valid(&m) && gw_mask(m.data+7)==targets && m.data[6]==PROFILE);
            ++holds;
        } else {
            assert(gi_control_valid(&m) && boards[0].running && boards[1].running);
            if(m.cmd==WMV_RELEASE_ALL) ++releases;
        }
        for(i=0;i<3;i++) {
            wmv_update_scope id=stored.id;
            if(i<2 && boards[i].boot) continue;
            id.target=addresses[i];
            gi_reply(&r,id,response,GW_GROUP_TARGET);
            gw_receive(&gw,&r,now);
        }
        return;
    }
    if(m.cmd==WMV_FRAGMENT || m.cmd==WMV_COMMIT_PAGE) assert(!m.to_addr);
    else assert(m.to_addr==12 || m.to_addr==SECOND);
    for(selected=0;selected<2;selected++) {
        struct board *b=&boards[selected];
        wmv_update_scope id=stored.id;
        id.target=addresses[selected];
        if(m.to_addr && m.to_addr!=id.target) continue;
        if(b->boot) {
            uint8_t action;
            if(selected && fault==BAD_FLASH && m.cmd==WMV_FINISH_IMAGE) b->flash[SIZE-1]^=1;
            action=gi_process(&b->loader,id,&m,&r);
            if(action==GI_LAUNCH) {
                b->running=1; b->boot=0;
            } else if(action==GI_REPLY) {
                if(r.cmd==WMV_PAGE_RESULT && selected && fault==LOST_ACK) continue;
                gw_receive(&gw,&r,now);
                if(r.cmd==WMV_PAGE_RESULT) gw_receive(&gw,&r,now); /* duplicate */
            }
        } else if(m.cmd==WMV_IDENTIFY) {
            gi_reply(&r,id,WMV_IDENTIFIED,PROFILE);
            gw_receive(&gw,&r,now);
        } else if(m.cmd==WMV_ENTER_BOOT) {
            assert(!b->running && stored.checkpoint==GW_ARMED);
            b->boot=b->loader.group=1;
        } else if(m.cmd==WMV_RUN_IMAGE && b->running) {
            gi_app_ready(&r,id,b->flash+fw_limit(PROFILE));
            if(selected && fault==BAD_APP) {
                r.data[7]^=1;
                fw_put(r.data+11,gi_crc(&r));
            }
            gw_receive(&gw,&r,now);
        }
    }
}
static void usb(uint8_t op,uint32_t mask)
{
    uint8_t p[44]={FW_BUS_VERSION,0,42},n=10;
    p[1]=op;
    if(op==GW_OPEN_GROUP) {
        p[6]=GW_GROUP_TARGET; p[7]=PROFILE;
        memcpy(p+8,image+8,8);
        gw_set_mask(p+16,mask);
        p[19]=4; p[20]=14; p[21]=SECOND; p[22]=12; n=27;
    } else if(op==GW_DATA) {
        assert(gw.chunk<PAGES*8);
        gw_set_index(p+6,gw.chunk);
        memcpy(p+8,image+FW_HEADER+gw.chunk*GW_BLOCK,GW_BLOCK); n=44;
    }
    fw_put(p+n-4,fw_crc(p,n-4));
    gw_request(&gw,4,26,now,p,n,out);
    assert(fw_get(out+16)==fw_get(p+n-4) && fw_crc(out,24)==fw_get(out+24));
    if(!out[13]) assert(fw_get(out+20)==(out[1]==GW_DONE ? fw_get(image+12) : targets));
}
static void start(uint8_t problem)
{
    memset(&gw,0,sizeof gw); memset(&stored,0,sizeof stored);
    memset(boards,0,sizeof boards);
    now=holds=releases=0; fault=problem;
}
static void run(uint8_t restart)
{
    unsigned i;
    usb(GW_OPEN_GROUP,targets);
    for(i=0;i<16000 && out[1]!=GW_DONE && out[1]!=GW_FAILED;i++) {
        tick();
        if(restart && gw.phase==GW_RUN && gw.running==gw_target_bit(12)) {
            assert(stored.checkpoint==GW_ARMED && !releases && boards[1].boot);
            memset(&gw,0,sizeof gw); gw.saved=stored;
            memset(&boards[1].loader,0,sizeof boards[1].loader); boards[1].loader.group=1;
            usb(GW_OPEN_GROUP,gw_target_bit(12)|gw_target_bit(14));
            assert(out[13]==GW_CONFLICT);
            image[12]^=1; usb(GW_OPEN_GROUP,targets); image[12]^=1;
            assert(out[13]==GW_CONFLICT);
            usb(GW_OPEN_GROUP,targets);
            restart=0;
        } else usb(gw.phase==GW_WRITE && !gw.part ? GW_DATA : GW_POLL,0);
    }
    assert(i<16000 && !restart);
}
int main(void)
{
    uint32_t i,c;
    targets=gw_target_bit(12)|gw_target_bit(SECOND);
    memset(image,0xff,sizeof image);
    memcpy(image,"OASC",4);
    image[4]=FW_VERSION; image[5]=PROFILE; image[6]=FW_BUS_VERSION; image[7]=0;
    fw_put(image+8,SIZE); memcpy(image+FW_HEADER,"\x0c\x94\x02\x00",4);
    memcpy(image+FW_HEADER+32,GW_GROUP_MAGIC,6); image[FW_HEADER+38]=1; image[FW_HEADER+39]=PROFILE;
    c=~fw_crc(image,12);
    for(i=0;i<SIZE;i++) c=fw_crc_byte(c,image[FW_HEADER+i]);
    fw_put(image+12,~c);
    assert(gw_group_image(image,FW_HEADER+SIZE));
    start(NORMAL);
    usb(GW_OPEN_GROUP,gw_target_bit(12)); assert(out[13]==GW_INVALID);
    usb(GW_OPEN_GROUP,targets|gw_target_bit(11)); assert(out[13]==GW_ROSTER_ERROR);
    usb(GW_OPEN_GROUP,targets|gw_target_bit(PROFILE==FW_GENIO_SJ2W ? 2 : 25));
    assert(out[13]==GW_INVALID && !holds);
    start(UNLISTED); run(0);
    assert(out[13]==GW_UNKNOWN_NODE && out[14]==11 && !holds && !stored.checkpoint);
    for(i=OLD_PEER;i<=BAD_FAMILY;i++) {
        start(i); run(0);
        assert(out[13]==(i<=OLD_LOADER ? GW_GROUP_UNSUPPORTED : GW_WRONG_TARGET));
        assert(out[14]==(i==OLD_PEER ? 14 : SECOND) && !holds && !stored.checkpoint);
    }
    for(i=LOST_ACK;i<=BAD_APP;i++) {
        start(i); run(0);
        assert(out[13]==(i==LOST_ACK ? GW_TIMEOUT : i==BAD_FLASH ? GW_FLASH_ERROR : GW_INSTALLED_MISMATCH));
        assert(out[14]==SECOND && !releases && stored.checkpoint==GW_ARMED);
        if(i==LOST_ACK) assert(boards[0].writes==2 && boards[1].writes==2);
    }
    start(NORMAL); run(1);
    assert(gw.phase==GW_DONE && !stored.checkpoint && releases>=3);
    assert(boards[0].writes==PAGES+2 && boards[1].writes==2*(PAGES+2));
    for(i=0;i<2;i++) assert(!memcmp(boards[i].flash,image+FW_HEADER,SIZE));
    printf("Group %02x: profile checks, missing ACK, verify failure and mixed restart passed\n",PROFILE);
    return 0;
}
