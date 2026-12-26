/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the compact B3 implementation with real WMV2 framing and
 * the same page stream sent by the panel. Only SPM/EEPROM are simulated. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static uint8_t read_byte(uint16_t a);
#define pgm_read_byte_far(p) read_byte((uint16_t)(p))
#include "bootloader/meter_avr.c"

static uint8_t flash[MANIFEST+FW_PAGE],file[MANIFEST+FW_HEADER],record[16];
static unsigned writes;
static uint8_t fail_half;
static wmv_message msg;
static uint16_t size;
static uint32_t crc;
static uint8_t read_byte(uint16_t a)
{
    assert(a<sizeof flash);
    return flash[a];
}
static uint8_t write_page(uint8_t n)
{
    unsigned offset=(unsigned)n*FW_PAGE;
    assert(offset+FW_PAGE<=sizeof flash);
    ++writes;
    memcpy(flash+offset,page,128);
    if(fail_half) return 0;
    memcpy(flash+offset+128,page+128,128);
    return 1;
}
void eeprom_read_block(void *dst,const void *src,size_t len)
{
    assert(src==GI_RECORD && len==13);
    memcpy(dst,record,len);
}

static uint8_t transmit(wmv_message *m)
{
    uint8_t frame[WMV_FRAME_MAX],i,n=wmv_encode(m,frame);
    assert(n);
    for(i=0;i<n;++i) receive(frame[i]);
    return ready;
}
static void sync_bus(uint8_t slots)
{
    wmv_message m={0};
    m.from_addr=1; m.cmd=WMV_SYNC; m.length=1; m.data[0]=slots;
    assert(!transmit(&m));
    assert(!pending());
}
static uint8_t dispatch(void)
{
    uint8_t result;
    if(!transmit(&msg)) return GI_IGNORE;
    result=process();
    ready=0;
    if(result==GI_REPLY) {
        wmv_message check={0};
        uint8_t wire[WMV_FRAME_MAX],length;
        assert(reply.from==address && reply.to==owner.gateway && !reply.flags);
        check.from_addr=address; check.to_addr=owner.gateway;
        check.length=reply.len; check.cmd=reply.cmd;
        memcpy(check.data,reply.data,reply.len);
        length=wmv_encode(&check,wire);
        assert(length==encode_reply()+2 && !memcmp(wire+2,&reply,length-2));
        if(reply.cmd==WMV_BOOT_READY)
            assert(gi_control_valid(&check) && fw_get(check.data+2)==owner.session && check.data[1]==MODEL);
        else {
            assert(reply.len==15 && fw_get(check.data)==owner.session);
            if(reply.cmd==WMV_PAGE_RESULT) assert(fw_get(check.data+11)==fw_crc(check.data,11));
            else assert(reply.cmd==WMV_IMAGE_RESULT && check.data[4]==MODEL &&
                        check.data[5]==msg.cmd && gi_crc(&check)==fw_get(check.data+11));
        }
    }
    return result;
}
static void session(uint8_t multi)
{
    uint8_t target=multi ? GW_GROUP_TARGET : address;
    record[0]=multi ? GI_GROUP_MARK : GI_MARK;
    record[1]=MODEL; record[2]=address; record[3]=3; record[4]=target;
    fw_put(record+5,0xfdfefc01); fw_put(record+9,fw_crc(record,9));
    assert(!gi_load_hold(&owner,address+1,&group));
    record[12]^=1; assert(!gi_load_hold(&owner,address,&group)); record[12]^=1;
    assert(gi_load_hold(&owner,address,&group) && group==multi && owner.target==target);
    state=GI_WAIT;
    sync_bus(32); assert(synced);
}
static void control(uint8_t cmd)
{
    wmv_control(&msg,owner,address,cmd,MODEL);
}
static void metadata(uint8_t cmd,uint16_t words)
{
    msg.from_addr=owner.gateway; msg.to_addr=address; msg.length=15; msg.cmd=cmd;
    fw_put(msg.data,owner.session); msg.data[4]=MODEL;
    gw_set_index(msg.data+5,words); fw_put(msg.data+7,crc); fw_put(msg.data+11,gi_crc(&msg));
}
static void command(uint8_t cmd,uint8_t status)
{
    metadata(cmd,size/2);
    assert(dispatch()==GI_REPLY && reply.data[6]==status && fw_get(reply.data+7)==crc);
}
static void fragment(uint8_t n,uint8_t i)
{
    msg.from_addr=owner.gateway; msg.to_addr=group ? 0 : address;
    msg.cmd=WMV_FRAGMENT; msg.length=15; fw_put(msg.data,owner.session);
    gw_set_index(msg.data+4,n); msg.data[6]=i;
    memcpy(msg.data+7,file+FW_HEADER+(unsigned)n*FW_PAGE+PIECE*i,PIECE);
    assert(dispatch()==GI_IGNORE);
}
static void commit(uint8_t n)
{
    msg.cmd=WMV_COMMIT_PAGE; msg.length=14;
    fw_put(msg.data+6,fw_crc(file+FW_HEADER+(unsigned)n*FW_PAGE,FW_PAGE));
    fw_put(msg.data+10,fw_crc(msg.data,10));
}
static void transfer(void)
{
    unsigned before;
    uint8_t n,i;
    command(WMV_BEGIN_IMAGE,FW_OK);
    before=writes;
    command(WMV_BEGIN_IMAGE,FW_OK);
    assert(writes==before && !bootable());
    command(WMV_FINISH_IMAGE,FW_SEQUENCE);
    for(n=0;n<(size+255)/256;n++) {
        before=writes;
        for(i=0;i<32;++i) fragment(n,i);
        commit(n);
        assert(dispatch()==GI_REPLY && reply.data[6]==WRITTEN && fw_get(reply.data+7)==fw_get(msg.data+6));
        assert(dispatch()==GI_REPLY && reply.data[6]==WRITTEN && writes==before+1);
    }
    assert(!bootable() && !memcmp(flash,file+FW_HEADER,size));
    control(WMV_RUN_IMAGE); assert(dispatch()==GI_IGNORE);
}
static void protocol_checks(void)
{
    uint8_t i,b[WMV_FRAME_MAX],n;
    unsigned before=writes;
    session(0);
    /* A valid SYNC must never be recognized inside an oversized payload. */
    receive(0xfe); receive(0xfc); receive(1); receive(0); receive(0);
    receive(0x20); receive(0xff);
    sync_bus(2);
    assert(synced);
    for(i=0;i<5;i++) tick();
    sync_bus(address); assert(!synced);
    control(WMV_ENTER_BOOT); assert(dispatch()==GI_IGNORE);
    sync_bus(32);
    n=wmv_encode(&msg,b);
    for(i=0;i<n;i++) receive(b[i]^(i==8));
    assert(!ready);
    for(i=0;i<5;i++) tick();
    assert(dispatch()==GI_REPLY && reply.cmd==WMV_BOOT_READY);
    control(WMV_ENTER_BOOT); msg.data[6]^=1; assert(dispatch()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size/2); msg.data[4]^=1; fw_put(msg.data+11,gi_crc(&msg));
    assert(dispatch()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size/2); msg.data[0]^=1; fw_put(msg.data+11,gi_crc(&msg));
    assert(dispatch()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size/2); msg.to_addr=0; fw_put(msg.data+11,gi_crc(&msg));
    assert(dispatch()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size/2); msg.from_addr=5; fw_put(msg.data+11,gi_crc(&msg));
    assert(dispatch()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,0x8004); assert(dispatch()==GI_REPLY && reply.data[6]==FW_BAD_IMAGE);
    metadata(WMV_BEGIN_IMAGE,MANIFEST/2+1); assert(dispatch()==GI_REPLY && reply.data[6]==FW_BAD_IMAGE);
    assert(writes==before);
    command(WMV_BEGIN_IMAGE,FW_OK);
    fragment(0,0); msg.to_addr=0; msg.data[6]=1;
    assert(dispatch()==GI_IGNORE && pieces==1);
    msg.to_addr=address; msg.data[6]=32;
    assert(dispatch()==GI_IGNORE && pieces==1);
    commit(0);
    assert(dispatch()==GI_REPLY && reply.data[6]==MISSING && fw_get(reply.data+7)==~UINT32_C(1));
    for(i=1;i<32;i++) fragment(0,i);
    commit(0); msg.data[6]^=1;
    assert(dispatch()==GI_IGNORE);
    fw_put(msg.data+10,fw_crc(msg.data,10));
    assert(dispatch()==GI_REPLY && reply.data[6]==BAD_CRC && !pieces);
    for(i=0;i<32;i++) fragment(0,i);
    commit(0); fail_half=1;
    assert(dispatch()==GI_REPLY && reply.data[6]==WRITE_FAILED && !bootable());
    fail_half=0; assert(dispatch()==GI_IGNORE);
    command(WMV_BEGIN_IMAGE,FW_OK);
    sync_bus(32);
    for(unsigned t=0;t<48000;t++) {
        tick();
        assert(slot==(t%129==address*4u+1u || t%129==address*4u+2u));
    }
    assert(!synced && !pending() && state==GI_WAIT);
}

static uint32_t image_crc(void)
{
    uint32_t c=~fw_crc(file,12);
    for(unsigned i=0;i<size;i++) c=fw_crc_byte(c,file[FW_HEADER+i]);
    return ~c;
}

static void wrong_calibration(void)
{
    /* A repackaged image can have valid checksums and a matching header
     * while its calibration marker still identifies another pickup. */
    uint8_t *marker=NULL;
    for(unsigned i=0;i+8<=size;i++)
        if(!memcmp(file+FW_HEADER+i,GW_GROUP_MAGIC,6)) marker=file+FW_HEADER+i;
    assert(marker && marker[6]==1 && marker[7]==MODEL);
    marker[7]^=1;
    crc=image_crc();
    session(0); transfer();
    command(WMV_FINISH_IMAGE,FW_VERIFY_FAILED);
    assert(!bootable());
    control(WMV_RUN_IMAGE); assert(dispatch()==GI_IGNORE);
    marker[7]^=1;
    crc=image_crc();
}

int main(int argc,char **argv)
{
    memset(file,0xff,sizeof file);
    address=MODEL<FW_PICKUP_V2_1 ? 31 : 9;
    if(argc>1) {
        FILE *in=fopen(argv[1],"rb");
        assert(in);
        size_t bytes=fread(file,1,sizeof file,in);
        assert(fgetc(in)==EOF && bytes>FW_HEADER);
        fclose(in);
        size=bytes-FW_HEADER;
        assert(fw_get(file+8)==size && fw_header_valid(file,MODEL));
    } else {
        const uint8_t magic[]=GW_GROUP_MAGIC;
        size=MANIFEST-10;
        memcpy(file,header,8); fw_put(file+8,size);
        for(unsigned i=0;i<size;i++) file[FW_HEADER+i]=(uint8_t)(i^0x56);
        file[16]=0x0c; file[17]=0x94; file[18]=48; file[19]=0;
        memcpy(file+FW_HEADER+253,magic,6);
        file[FW_HEADER+259]=1; file[FW_HEADER+260]=MODEL;
        fw_put(file+12,~(uint32_t)0);
    }
    crc=image_crc();
    if(argc>1) assert(crc==fw_get(file+12));
    protocol_checks();
    wrong_calibration();
    for(uint8_t multi=0;multi<2;multi++) {
        session(multi); transfer();
        if(multi) {
            flash[133]^=1; command(WMV_FINISH_IMAGE,FW_VERIFY_FAILED);
            assert(!bootable());
            session(multi); transfer();
        }
        command(WMV_FINISH_IMAGE,FW_OK); command(WMV_FINISH_IMAGE,FW_OK);
        assert(bootable());
        control(WMV_RUN_IMAGE); assert(dispatch()==GI_LAUNCH);
        flash[MANIFEST+12]^=1;
        assert(dispatch()==GI_IGNORE && !bootable());
    }
    printf("Meter B3 %02x: %u bytes, single/group stream, torn page, reset and CRC passed\n",MODEL,size);
    return 0;
}
