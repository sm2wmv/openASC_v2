/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "update.h"

uint8_t fw_verify_image(const uint8_t *header)
{
    uint32_t i,size=fw_get(header+8),crc=~fw_crc(header,12);
    uint8_t reset[4];
    for(i=0;i<4;i++) reset[i]=flash_read(i);
    if(!fw_reset_valid(reset,size)) return 0;
    for(i=0;i<size;i++) crc=fw_crc_byte(crc,flash_read(i));
    return ~crc==fw_get(header+12);
}

uint8_t fw_bootable(uint8_t target)
{
    uint8_t i,header[FW_HEADER];
    for(i=0;i<FW_HEADER;i++) header[i]=flash_read(fw_limit(target)+i);
    return fw_header_valid(header,target) && fw_verify_image(header);
}

/* No caller-supplied flash address reaches the SPM adapter. A BEGIN always
 * invalidates the old manifest before the first application page can change.
 * Power loss at any point leaves either a verified image or the loader. */
uint8_t fw_process(fw_update *u,uint8_t target,const uint8_t *p,uint8_t n)
{
    uint32_t offset,size;
    uint8_t count;
    if(!fw_request_valid(p,n) || p[5]!=target) return FW_BAD_IMAGE;
    offset=fw_get(p+7);
    count=n-FW_REQUEST;
    switch(p[6]) {
    case FW_HELLO:
        if(count) return FW_BAD_IMAGE;
        fw_put(u->header+12,offset);
        u->active=1;
        return FW_OK;
    case FW_BEGIN:
        if(u->active!=1 || count!=FW_HEADER || !fw_header_valid(p+11,target) ||
           offset!=fw_get(u->header+12) || offset!=fw_get(p+11+12)) return FW_BAD_IMAGE;
        memcpy(u->header,p+11,FW_HEADER);
        memset(u->page,0xff,FW_PAGE);
        if(!flash_page(fw_limit(target),u->page)) return FW_WRITE_FAILED;
        u->active=2; u->next=0;
        return FW_OK;
    case FW_DATA:
        if(u->active!=2 || offset!=u->next) return FW_SEQUENCE;
        size=fw_get(u->header+8);
        if(!count || offset>=size || count!=(size-offset>FW_CHUNK ? FW_CHUNK : size-offset))
            return FW_SEQUENCE;
        memcpy(u->page+(offset%FW_PAGE),p+11,count);
        u->next+=count;
        if(!(u->next%FW_PAGE) || u->next==size) {
            if(!flash_page(offset-offset%FW_PAGE,u->page)) {
                u->active=0; return FW_WRITE_FAILED;
            }
            memset(u->page,0xff,FW_PAGE);
        }
        return FW_OK;
    case FW_FINISH:
        if(u->active!=2 || count || offset!=fw_get(u->header+12) || u->next!=fw_get(u->header+8))
            return FW_SEQUENCE;
        u->active=0;
        if(!fw_verify_image(u->header)) return FW_VERIFY_FAILED;
        memcpy(u->page,u->header,FW_HEADER);
        if(!flash_page(fw_limit(target),u->page)) return FW_WRITE_FAILED;
        return FW_OK;
    default: return FW_SEQUENCE;
    }
}
