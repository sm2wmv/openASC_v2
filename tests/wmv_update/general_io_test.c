/* SPDX-License-Identifier: GPL-3.0-or-later
 * The same image receiver and SPM boundaries used by the General I/O AVR.
 * With a filename, stream a packaged update instead of the large test image.
 */
#include <assert.h>
#include <stdio.h>
#include "bootloader/general_io.h"
static uint8_t memory[FW_MB_BOOT],image[FW_MB_BOOT];
static unsigned writes;
static const wmv_update_scope id={UINT32_C(0xfe32fd78),4,12};
static gi_loader loader;
static wmv_message request,reply;
uint8_t flash_read(uint32_t address)
{
    assert(address<FW_MB_BOOT);
    return memory[address];
}
uint8_t flash_page(uint32_t address,const uint8_t *bytes)
{
    assert(address<FW_MB_BOOT && !(address%FW_PAGE));
    memcpy(memory+address,bytes,FW_PAGE);
    ++writes;
    return 1;
}
static uint8_t send_request(void)
{
    return gi_process(&loader,id,&request,&reply);
}
static void control(uint8_t command,uint8_t board)
{
    request.from_addr=id.gateway; request.to_addr=id.target; request.cmd=command;
    request.length=10; request.data[0]=1; request.data[1]=board;
    fw_put(request.data+2,id.session); fw_put(request.data+6,gi_crc(&request));
}
static void metadata(uint8_t command,uint32_t size,uint32_t crc)
{
    request.cmd=command; request.length=15;
    fw_put(request.data,id.session);
    request.data[4]=OPENASC_GENERAL_IO;
    request.data[5]=(uint8_t)(size>>1); request.data[6]=(uint8_t)(size>>9);
    fw_put(request.data+7,crc); fw_put(request.data+11,gi_crc(&request));
}
static void page(uint16_t index)
{
    uint8_t i;
    const uint8_t *p=image+FW_HEADER+(uint32_t)index*FW_PAGE;
    unsigned before=writes;
    request.cmd=WMV_FRAGMENT; request.length=15;
    request.data[4]=(uint8_t)index; request.data[5]=(uint8_t)(index>>8);
    for(i=0;i<32;++i) {
        request.data[6]=i;
        memcpy(request.data+7,p+8*i,8);
        assert(send_request()==GI_IGNORE);
    }
    request.cmd=WMV_COMMIT_PAGE; request.length=14;
    fw_put(request.data+6,fw_crc(p,FW_PAGE));
    fw_put(request.data+10,fw_crc(request.data,10));
    assert(send_request()==GI_REPLY && reply.data[6]==WRITTEN);
    assert(reply.from_addr==id.target && reply.to_addr==id.gateway);
    assert(send_request()==GI_REPLY && writes==before+1);
}

static void group_transfer(uint32_t size,uint32_t crc,uint8_t expected)
{
    uint16_t i;
    unsigned before=writes;
    memset(&loader,0,sizeof loader);
    loader.group=1;
    control(WMV_ENTER_BOOT,OPENASC_GENERAL_IO);
    request.to_addr=0; fw_put(request.data+6,gi_crc(&request));
    assert(send_request()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size,crc);
    assert(send_request()==GI_IGNORE && writes==before);
    request.to_addr=id.target; metadata(WMV_BEGIN_IMAGE,size,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==FW_OK);
    assert(!fw_bootable(OPENASC_GENERAL_IO));
    request.cmd=WMV_FRAGMENT;
    request.data[4]=request.data[5]=request.data[6]=0;
    request.to_addr=id.target+1;
    assert(send_request()==GI_IGNORE && !loader.pages.received);
    request.to_addr=0; request.from_addr++;
    assert(send_request()==GI_IGNORE && !loader.pages.received);
    request.from_addr=id.gateway; request.data[0]^=1;
    assert(send_request()==GI_IGNORE && !loader.pages.received);
    request.data[0]^=1; request.flags=WMV_ACK_REQUEST;
    assert(send_request()==GI_IGNORE && !loader.pages.received);
    request.flags=0;
    /* A lagging follower identifies its own missing fragments. The gateway
     * can repeat the same page for a mix of complete and incomplete boards. */
    memcpy(request.data+7,image+FW_HEADER,8);
    assert(send_request()==GI_IGNORE && loader.pages.received==1);
    request.cmd=WMV_COMMIT_PAGE; request.length=14;
    fw_put(request.data+6,fw_crc(image+FW_HEADER,FW_PAGE));
    fw_put(request.data+10,fw_crc(request.data,10));
    assert(send_request()==GI_REPLY && reply.data[6]==MISSING && reply.from_addr==id.target &&
           fw_get(reply.data+7)==UINT32_MAX-1 && writes==before+1);
    for(i=0;i<(size+FW_PAGE-1)/FW_PAGE;++i) page(i);
    metadata(WMV_FINISH_IMAGE,size,crc);
    assert(send_request()==GI_IGNORE && !fw_bootable(OPENASC_GENERAL_IO));
    request.to_addr=id.target; metadata(WMV_FINISH_IMAGE,size,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==expected);
    assert(fw_bootable(OPENASC_GENERAL_IO)==(expected==FW_OK));
    control(WMV_RUN_IMAGE,OPENASC_GENERAL_IO);
    request.to_addr=0; fw_put(request.data+6,gi_crc(&request));
    assert(send_request()==GI_IGNORE);
    control(WMV_RUN_IMAGE,OPENASC_GENERAL_IO);
    assert(send_request()==(expected==FW_OK ? GI_LAUNCH : GI_IGNORE));
}

static void group_markers(void)
{
    uint8_t variant,*p=image+FW_HEADER;
    const uint16_t size=288;
    fw_put(image+8,size);
    for(variant=0;variant<5;variant++) {
        uint32_t crc,i;
        /* Genuine image checksums, with the marker crossing a page boundary. */
        memset(p+4,0xff,2*FW_PAGE-4);
        if(variant) {
            memcpy(p+253,GW_GROUP_MAGIC,6); p[259]=1; p[260]=OPENASC_GENERAL_IO;
            if(variant==1) p[259]=2;
            if(variant==2) p[260]^=1;
            if(variant==3) memcpy(p+64,p+253,8);
        }
        crc=~fw_crc(image,12);
        for(i=0;i<size;i++) crc=fw_crc_byte(crc,p[i]);
        fw_put(image+12,~crc);
        assert(gw_group_image(image,size+FW_HEADER)==(variant==4));
        group_transfer(size,~crc,variant==4 ? FW_OK : FW_BAD_IMAGE);
    }
}
int main(int argc,char **argv)
{
    uint32_t size=66112,crc,i;
    memset(image,0xff,sizeof image);
    memset(memory,0xff,sizeof memory);
    if(argc==2) {
        FILE *input=fopen(argv[1],"rb");
        size_t n;
        assert(input);
        n=fread(image,1,sizeof image,input);
        assert(feof(input) && n>=FW_HEADER);
        fclose(input);
        size=fw_get(image+8);
        assert(n==size+FW_HEADER && fw_header_valid(image,OPENASC_GENERAL_IO));
    } else {
        memcpy(image,"OASC",4); image[4]=1; image[5]=OPENASC_GENERAL_IO;
        image[6]=FW_BUS_VERSION; image[7]=0; fw_put(image+8,size);
        for(i=0;i<size;++i) image[FW_HEADER+i]=(uint8_t)(i*13u+i/256u);
        memcpy(image+FW_HEADER,"\x0c\x94\x02\x00",4);
        memcpy(image+48,GW_GROUP_MAGIC,6); image[54]=1; image[55]=OPENASC_GENERAL_IO;
        crc=~fw_crc(image,12);
        for(i=0;i<size;++i) crc=fw_crc_byte(crc,image[FW_HEADER+i]);
        fw_put(image+12,~crc);
    }
    crc=fw_get(image+12);
    control(WMV_ENTER_BOOT,FW_MOTHERBOARD);
    assert(send_request()==GI_IGNORE);
    control(WMV_ENTER_BOOT,OPENASC_GENERAL_IO);
    assert(send_request()==GI_REPLY && reply.cmd==WMV_BOOT_READY && gi_control_valid(&reply));
    metadata(WMV_BEGIN_IMAGE,FW_MB_BOOT,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==FW_BAD_IMAGE && !writes);
    metadata(WMV_BEGIN_IMAGE,size,crc);
    request.data[4]^=1; fw_put(request.data+11,gi_crc(&request));
    assert(send_request()==GI_IGNORE && !writes);
    metadata(WMV_BEGIN_IMAGE,size,crc);
    request.data[11]^=1; assert(send_request()==GI_IGNORE && !writes);
    metadata(WMV_BEGIN_IMAGE,size,crc);
    request.to_addr=0; assert(send_request()==GI_IGNORE && !writes);
    request.to_addr=id.target;
    assert(send_request()==GI_REPLY && reply.data[6]==FW_OK);
    assert(send_request()==GI_REPLY && writes==1);
    request.to_addr=0; request.cmd=WMV_FRAGMENT;
    request.data[4]=request.data[5]=request.data[6]=0;
    assert(send_request()==GI_IGNORE && !loader.pages.received);
    request.cmd=WMV_COMMIT_PAGE; request.length=14;
    fw_put(request.data+10,fw_crc(request.data,10));
    assert(send_request()==GI_IGNORE && writes==1);
    request.to_addr=id.target;
    page(0);
    metadata(WMV_FINISH_IMAGE,size,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==FW_SEQUENCE);
    memset(&loader,0,sizeof loader);
    assert(!fw_bootable(OPENASC_GENERAL_IO));
    control(WMV_RUN_IMAGE,OPENASC_GENERAL_IO); assert(send_request()==GI_IGNORE);
    metadata(WMV_BEGIN_IMAGE,size,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==FW_OK);
    for(i=0;i<(size+FW_PAGE-1)/FW_PAGE;++i) page((uint16_t)i);
    metadata(WMV_FINISH_IMAGE,size,crc);
    assert(send_request()==GI_REPLY && reply.data[6]==FW_OK);
    assert(!memcmp(memory,image+FW_HEADER,size) && fw_bootable(OPENASC_GENERAL_IO));
    assert(!fw_bootable(FW_MOTHERBOARD));
    control(WMV_RUN_IMAGE,OPENASC_GENERAL_IO); assert(send_request()==GI_LAUNCH);
    memory[size-1]^=1;
    assert(!fw_bootable(OPENASC_GENERAL_IO));
    assert(send_request()==GI_IGNORE && loader.state==GI_WAIT);
    if(argc==2) group_transfer(size,crc,gw_group_image(image,size+FW_HEADER) ? FW_OK : FW_BAD_IMAGE);
    else group_markers();
    printf("General IO profile %02x: %lu bytes, single and group checks, restart, duplicate commit and CRC passed\n",
           OPENASC_GENERAL_IO,(unsigned long)size);
    return 0;
}
