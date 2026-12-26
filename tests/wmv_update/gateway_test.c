/* SPDX-License-Identifier: GPL-3.0-or-later
 * Same C gateway and target receiver as the MCUs. Model a panel at 4,
 * the selected device at 12 (or Driver V2 master at 1) and a peer at 6. UART timing,
 * GPIO, EEPROM and participant replies are simulated.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "front_panel/gateway.h"
#include "bootloader/general_io.h"
#include "bootloader/scan_protocol.h"
#include "wmv_bus/bus_commands.h"

#ifdef TEST_MASTER_DRIVER
#if OPENASC_GENERAL_IO != FW_DRIVER_V2
#error Only Driver V2 can be updated while providing SYNC
#endif
enum { TARGET_ADDRESS=1 };
#else
enum { TARGET_ADDRESS=12 };
#endif
static gw_state gw;
static gw_record stored;
static gi_loader loader;
static uint32_t now,last;
static uint8_t flash[FW_MB_BOOT];
static wmv_message pending;
static uint8_t boot,running,unsafe,absent,foreign,drop_piece,drop_ack,skipped,profile;
static unsigned writes;
static uint8_t flip_piece,corrupt_flash,wrong_image,legacy,busy,miss_release;
static unsigned holds,probes;
static uint8_t omit_driver,omit_peer;
uint8_t gw_persist(const gw_record *r) { stored=*r; return 1; }
uint8_t gw_local_safe(void) { return !unsafe; }
uint8_t gw_idle(void) { return 1; }
uint8_t gw_unlisted(const uint8_t *list,uint8_t count)
{ (void)list; (void)count; return foreign; }
/* Use the held endpoints' real TX policy, framing, RX parser and filter.
 * The separate scheduler simulation covers contention on a shared clock. */
static wmv_message wire(const wmv_message *m)
{
    wmv_bus sender,listener;
    wmv_message decoded;
    uint8_t frame[WMV_FRAME_MAX],i,n;
    assert(wmv_init(&sender,m->from_addr,0,0));
    assert(wmv_init(&listener,m->to_addr ? m->to_addr : 6,0,0));
    sender.device_count=listener.device_count=25;
    sender.synchronized=listener.synchronized=sender.slot_active=1;
    if(gw.saved.checkpoint)
        assert(wmv_hold_begin(&sender,gw.saved.id) && wmv_hold_begin(&listener,gw.saved.id));
    assert(wmv_send(&sender,m)==WMV_OK);
    n=wmv_next_tx(&sender,frame);
    assert(n==m->length+WMV_FRAME_MAX-WMV_PAYLOAD_MAX);
    for(i=0;i<n;++i) wmv_rx_byte(&listener,frame[i]);
    wmv_tx_complete(&sender);
    assert(wmv_receive(&listener,&decoded) && decoded.cmd==m->cmd);
    return decoded;
}
static void deliver(const wmv_message *m)
{
    wmv_message received=wire(m);
    gw_receive(&gw,&received,now);
}
uint8_t gw_send(const wmv_message *m)
{
    assert(!pending.cmd && m->from_addr==4 && !m->flags);
    if(m->cmd==WMV_FRAGMENT) {
        assert(now-last>=27u);
        last=now;
    }
    pending=wire(m);
    return 1;
}
uint8_t flash_read(uint32_t address) { assert(address<FW_MB_BOOT); return flash[address]; }
uint8_t flash_page(uint32_t address,const uint8_t *page)
{
    assert(address<FW_MB_BOOT && !(address%256));
    memcpy(flash+address,page,256);
    ++writes;
    return 1;
}
static void respond(uint8_t addr,uint8_t cmd,uint8_t value)
{
    wmv_update_scope who=gw.saved.id;
    wmv_message m={0};
    who.target=addr;
    gi_reply(&m,who,cmd,value);
    deliver(&m);
}
static void identify_peer(const wmv_message *q,uint8_t address,uint8_t capabilities)
{
    wmv_message m={0};
    m.from_addr=address; m.to_addr=4; m.cmd=WMV_UNIT_INFO;
    m.length=4+SCAN_RECORD;
    fw_put(m.data,fw_get(q->data));
    m.data[4]=address;
    m.data[5]=address!=TARGET_ADDRESS ? 1 : profile==FW_DRIVER_V2 ? 2 : profile==FW_GENIO_PA ? 7 : 4;
    m.data[6]=address==TARGET_ADDRESS ? profile : FW_FRONT;
    m.data[7]=capabilities;
    if(address==1) m.data[7]|=UNIT_MASTER;
    if(q->cmd==WMV_GROUP_PROBE && capabilities) {
        m.data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED;
        if(address==1) m.data[7]|=UNIT_GROUP_MASTER|UNIT_GROUP_LOADER;
        m.data[7]&=~(address==1 ? omit_driver : omit_peer);
    }
    deliver(&m);
}
static void one_tick(void)
{
    wmv_message m,reply;
    uint8_t action;
    now+=5;
    gw_poll(&gw,now,25);
    if(!pending.cmd) return;
    m=pending; pending.cmd=0;
    if(m.cmd==WMV_DISCOVER || m.cmd==WMV_GROUP_PROBE) {
        ++probes;
        assert(!m.to_addr && !stored.checkpoint && m.length==4);
        if(TARGET_ADDRESS==1) {
            /* The ordinary inventory nonce must never satisfy the master probe. */
            assert((m.cmd==WMV_GROUP_PROBE)==(fw_get(m.data)==gw.saved.id.session));
        } else assert(m.cmd==WMV_DISCOVER && fw_get(m.data)==gw.saved.id.session);
        if(!absent) identify_peer(&m,6,legacy ? 0 : UNIT_HOLD);
        identify_peer(&m,TARGET_ADDRESS,UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE);
        return;
    }
    if(!m.to_addr) {
        uint8_t response=m.cmd==WMV_HOLD_ALL ? WMV_HELD :
                         m.cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED;
        assert(gi_control_valid(&m) && m.data[1]==TARGET_ADDRESS);
        if(m.cmd==WMV_RESTORE || m.cmd==WMV_RELEASE_ALL) assert(running);
        if(m.cmd==WMV_HOLD_ALL) ++holds;
        if(!absent && !busy && !(miss_release && m.cmd==WMV_RELEASE_ALL))
            respond(6,response,TARGET_ADDRESS);
        if(!boot) respond(TARGET_ADDRESS,response,TARGET_ADDRESS);
        return;
    }
    assert(m.to_addr==TARGET_ADDRESS);
    if(!boot && m.cmd==WMV_IDENTIFY) { respond(TARGET_ADDRESS,WMV_IDENTIFIED,profile); return; }
    if(!boot && !running && m.cmd==WMV_ENTER_BOOT) { boot=1; return; }
    if(!boot && running && m.cmd==WMV_RUN_IMAGE) {
        gi_app_ready(&reply,gw.saved.id,flash+fw_limit(profile));
        if(wrong_image) {
            reply.data[7]^=1;
            fw_put(reply.data+11,gi_crc(&reply));
        }
        deliver(&reply);
        return;
    }
    if(!boot) return;
    if(m.cmd==WMV_FRAGMENT && drop_piece && m.data[6]==8) { drop_piece=0; return; }
    if(m.cmd==WMV_FRAGMENT && flip_piece && m.data[6]==8) { flip_piece=0; m.data[9]^=1; }
    if(m.cmd==WMV_FINISH_IMAGE && corrupt_flash) flash[gw.size-1]^=1;
    action=gi_process(&loader,gw.saved.id,&m,&reply);
    if(action==GI_LAUNCH) {
        assert(fw_bootable(OPENASC_GENERAL_IO));
        boot=0; running=1;
    } else if(action==GI_REPLY) {
        if(reply.cmd==WMV_PAGE_RESULT && reply.data[6]==WRITTEN && drop_ack) { drop_ack=0; return; }
        if(reply.cmd==WMV_RELEASED) assert(0);
        deliver(&reply);
    }
}
void sim_start(void)
{
    memset(&gw,0,sizeof gw); memset(&stored,0,sizeof stored);
    memset(&loader,0,sizeof loader); memset(flash,0xff,sizeof flash);
    writes=now=last=boot=running=unsafe=absent=foreign=skipped=0;
    probes=holds=legacy=busy=miss_release=0;
    profile=OPENASC_GENERAL_IO; drop_piece=drop_ack=flip_piece=1;
    corrupt_flash=wrong_image=omit_driver=omit_peer=0;
}
void sim_gateway(const uint8_t *request,uint8_t n,uint8_t out[GW_REPLY])
{
    unsigned i;
    for(i=0;i<60;++i) {
        one_tick();
        if(gw.phase==GW_WRITE && !gw.part) break;
    }
    gw_request(&gw,4,25,now,request,n,out);
}
int sim_verified(const uint8_t *app,uint32_t length)
{
    return running && !stored.checkpoint && gw.phase==GW_DONE && !memcmp(app,flash,length) &&
           fw_bootable(OPENASC_GENERAL_IO);
}

#ifdef GATEWAY_TEST_MAIN
static uint8_t input[FW_MB_BOOT+256],result[GW_REPLY];
static void checksum(uint32_t size)
{
    uint32_t i,c=~fw_crc(input,12);
    for(i=0;i<size;i++) c=fw_crc_byte(c,input[FW_HEADER+i]);
    fw_put(input+12,~c);
}
static void usb(uint8_t op)
{
    uint8_t p[44]={FW_BUS_VERSION,0,42},n=10;
    p[1]=op==GW_OPEN && FW_IS_SERIAL(OPENASC_GENERAL_IO) ? GW_OPEN_ISOLATED : op;
    if(op==GW_OPEN) {
        p[6]=TARGET_ADDRESS; p[7]=OPENASC_GENERAL_IO; memcpy(p+8,input+8,8);
        p[16]=4; p[17]=6; p[18]=TARGET_ADDRESS; n=23;
    }
    if(op==GW_DATA) {
        uint16_t index=gw_index(result+8);
        gw_set_index(p+6,index);
        memcpy(p+8,input+FW_HEADER+(uint32_t)index*32u,32); n=44;
    }
    fw_put(p+n-4,fw_crc(p,n-4));
    sim_gateway(p,n,result);
    assert(fw_get(result+16)==fw_get(p+n-4) && fw_crc(result,24)==fw_get(result+24));
}
static void run(int disconnect)
{
    unsigned i;
    usb(GW_OPEN);
    for(i=0;i<20000 && result[1]!=GW_DONE && result[1]!=GW_FAILED;++i) {
        if(disconnect && !skipped && gw.phase==GW_WRITE && gw.chunk>9) {
            unsigned k;
            skipped=1;
            for(k=0;k<1100;k++) one_tick();
            assert(stored.checkpoint==GW_ARMED && !running && gw.phase==GW_FAILED);
            memset(&gw,0,sizeof gw); gw.saved=stored;
            usb(GW_OPEN);
        } else usb(result[10] ? GW_DATA : GW_POLL);
    }
    assert(i<20000);
}
int main(int argc,char **argv)
{
    uint32_t size;
    memset(input,0xff,sizeof input);
    if(argc==2) {
        FILE *f=fopen(argv[1],"rb");
        size_t n;
        assert(f);
        n=fread(input,1,sizeof input,f);
        fclose(f);
        size=fw_get(input+8);
        assert(n==size+16 && fw_header_valid(input,OPENASC_GENERAL_IO));
    } else {
        uint32_t i;
        size=770;
        memcpy(input,"OASC",4); input[4]=1; input[5]=OPENASC_GENERAL_IO;
        input[6]=FW_BUS_VERSION; input[7]=0; fw_put(input+8,size);
        for(i=0;i<size;i++) input[16+i]=(uint8_t)(i^23);
        memcpy(input+16,"\x0c\x94\x02\x00",4);
        memcpy(input+48,GW_GROUP_MAGIC,6); input[54]=1; input[55]=OPENASC_GENERAL_IO;
        if(TARGET_ADDRESS==1) {
            /* Bypass the host's file check. Even a CRC-correct group-only
             * image must leave the SYNC master's manifest invalid. */
            checksum(size);
            sim_start(); run(0);
            assert(result[13]==GW_FLASH_ERROR && result[14]==FW_BAD_IMAGE);
            assert(stored.checkpoint==GW_ARMED && !running && !fw_bootable(OPENASC_GENERAL_IO));
            memcpy(input+56,GW_MASTER_MAGIC,6);
        }
        checksum(size);
    }
    if(TARGET_ADDRESS==1) {
        const uint8_t required[]={UNIT_GROUP_MASTER,UNIT_GROUP_LOADER,UNIT_IMAGE,UNIT_GROUP_EXTENDED};
        unsigned i;
        assert(gw_profile_bit(FW_DRIVER_V2,1)==UINT32_C(0x800000));
        for(i=0;i<sizeof required;i++) {
            sim_start(); omit_driver=required[i]; run(0);
            assert(result[13]==GW_GROUP_UNSUPPORTED && result[14]==1);
            assert(!stored.checkpoint && !holds && !writes);
        }
        sim_start(); omit_driver=UNIT_MASTER; run(0);
        assert(result[13]==GW_WRONG_TARGET && result[14]==1 && !stored.checkpoint && !holds && !writes);
        sim_start(); omit_peer=UNIT_GROUP_EXTENDED; run(0);
        assert(result[13]==GW_GROUP_UNSUPPORTED && result[14]==6 && !stored.checkpoint && !holds && !writes);
    }
    sim_start(); unsafe=1; usb(GW_OPEN);
    assert(result[13]==GW_UNSAFE && !stored.checkpoint);
    sim_start(); foreign=7; usb(GW_OPEN);
    assert(result[13]==GW_UNKNOWN_NODE && !stored.checkpoint);
    sim_start(); absent=1; run(0);
    assert(result[13]==(TARGET_ADDRESS==1 ? GW_GROUP_UNSUPPORTED : GW_MISSING));
    assert(result[14]==6 && !stored.checkpoint && !writes && probes && !holds);
    sim_start(); legacy=1; run(0);
    assert(result[13]==GW_MISSING && !stored.checkpoint && !writes && !holds);
    sim_start(); usb(GW_OPEN);
    assert(gw_probing(&gw) && !stored.checkpoint);
    now+=5001;
    one_tick();
    assert(gw.phase==GW_FAILED && !stored.checkpoint && !holds);
    usb(GW_OPEN);
    assert(gw_probing(&gw) && !stored.checkpoint);
    sim_start(); busy=1; run(0);
    assert(gw.phase==GW_FAILED && stored.checkpoint==GW_CANCELLING && !writes);
    assert(result[13]==GW_TIMEOUT && result[14]==6);
    /* A reset and the same OPEN must resume cancellation, even when the
     * busy node never sent HELD. No new HOLD or discovery may be sent. */
    memset(&gw,0,sizeof gw); gw.saved=stored; busy=0; holds=probes=0;
    run(0);
    assert(result[13]==GW_INTERRUPTED && !stored.checkpoint && !holds && !probes && !writes);
    sim_start(); profile=FW_MOTHERBOARD; run(0);
    assert(result[13]==GW_WRONG_TARGET && !stored.checkpoint && !writes && !holds);
    sim_start(); corrupt_flash=1; run(0);
    assert(result[13]==GW_FLASH_ERROR && result[14]==FW_VERIFY_FAILED && stored.checkpoint==GW_ARMED);
    assert(!running && !fw_bootable(OPENASC_GENERAL_IO));
    sim_start(); wrong_image=1; run(0);
    assert(result[13]==GW_INSTALLED_MISMATCH && stored.checkpoint==GW_ARMED && gw.phase==GW_FAILED);
    sim_start(); run(0);
    assert(!drop_piece && !drop_ack && !flip_piece && sim_verified(input+16,size));
    assert(fw_get(result+20)==fw_get(input+12));
    assert(writes==2+(size+255)/256);
    sim_start(); run(1);
    assert(skipped && sim_verified(input+16,size));
    sim_start(); miss_release=1; run(0);
    assert(result[13]==GW_TIMEOUT && result[14]==6 && stored.checkpoint==GW_RELEASING);
    memset(&gw,0,sizeof gw); gw.saved=stored; miss_release=0; holds=probes=0;
    run(0);
    assert(!holds && !probes && sim_verified(input+16,size));
    printf("Gateway %02x at %u: %lu bytes, retries, corrupted flash, post-boot CRC, USB loss and restore passed\n",
           OPENASC_GENERAL_IO,(unsigned)TARGET_ADDRESS,(unsigned long)size);
    return 0;
}
#endif
