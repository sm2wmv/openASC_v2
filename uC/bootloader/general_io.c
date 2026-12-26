/* SPDX-License-Identifier: GPL-3.0-or-later
 * The boot section accepts only the gateway/session recorded by the idle
 * application. The target MCU never accepts a caller-supplied flash address.
 */
#include "general_io.h"

static uint8_t begin(gi_loader *l,wmv_update_scope id,uint32_t size,uint32_t crc)
{
    uint8_t *h=l->header;
    /* A repeated BEGIN before the first page is idempotent. A reconnect
     * after completed pages deliberately restarts the stream at zero. */
    if(l->state==GI_RECEIVING && !l->pages.next && fw_get(h+8)==size && fw_get(h+12)==crc) return FW_OK;
    if(size<6 || size>fw_limit(OPENASC_GENERAL_IO)) return FW_BAD_IMAGE;
    l->state=GI_WAIT;
    h[0]='O'; h[1]='A'; h[2]='S'; h[3]='C';
    h[4]=FW_VERSION; h[5]=OPENASC_GENERAL_IO; h[6]=FW_BUS_VERSION; h[7]=0;
    fw_put(h+8,size); fw_put(h+12,crc);
    memset(&l->pages,0,sizeof l->pages);
    memset(l->pages.buffer,0xff,FW_PAGE);
    if(!flash_page(fw_limit(OPENASC_GENERAL_IO),l->pages.buffer)) return FW_WRITE_FAILED;
    l->pages.gateway=id.gateway; l->pages.address=id.target; l->pages.session=id.session;
    l->pages.group=l->group;
    l->pages.pages=(size+FW_PAGE-1)/FW_PAGE;
    l->state=GI_RECEIVING;
    return FW_OK;
}

/* A legacy application cannot resume a group hold. Check the programmed
 * bytes independently of the host, before making the application bootable.
 * The magic contains its first byte only once, so a mismatch can restart
 * the match at the current byte. Never search the final page's padding. */
static uint8_t group_application(uint32_t size,uint8_t master)
{
    const uint8_t magic[]=GW_GROUP_MAGIC;
    uint8_t matched=0,found=0;
    uint32_t i;
    for(i=0;i<size;i++) {
        uint8_t b=flash_read(i);
        matched=b==magic[matched] ? matched+1 : b==magic[0];
        if(matched==sizeof magic-1) {
            if(found || i+2>=size || flash_read(i+1)!=1 || flash_read(i+2)!=OPENASC_GENERAL_IO)
                return 0;
            if(master) {
                uint8_t j;
                const uint8_t role[]=GW_MASTER_MAGIC;
                if(i+2+sizeof role>size) return 0;
                for(j=0;j<sizeof role-1;j++) if(flash_read(i+3+j)!=role[j]) return 0;
            }
            found=1;
            matched=0;
        }
    }
    return found;
}

static uint8_t finish(gi_loader *l,uint32_t size,uint32_t crc)
{
    if(!l->state || fw_get(l->header+8)!=size || fw_get(l->header+12)!=crc ||
       l->pages.next!=l->pages.pages) return FW_SEQUENCE;
    if(l->state==GI_VERIFIED) return FW_OK;
    if(!fw_verify_image(l->header)) { l->state=GI_WAIT; return FW_VERIFY_FAILED; }
    uint8_t master=OPENASC_GENERAL_IO==FW_DRIVER_V2 && l->pages.address==1;
    if((master || l->group || OPENASC_GENERAL_IO>FW_GENIO_SK3W) && !group_application(size,master)) {
        l->state=GI_WAIT;
        return FW_BAD_IMAGE;
    }
    memset(l->pages.buffer,0xff,FW_PAGE);
    memcpy(l->pages.buffer,l->header,FW_HEADER);
    if(!flash_page(fw_limit(OPENASC_GENERAL_IO),l->pages.buffer)) return FW_WRITE_FAILED;
    l->state=GI_VERIFIED;
    return FW_OK;
}

uint8_t gi_process(gi_loader *l,wmv_update_scope id,const wmv_message *m,wmv_message *reply)
{
    uint32_t size,crc;
    uint8_t status;
    if(!id.session || !id.gateway || id.gateway==id.target || !id.target || id.target==255 ||
       (id.target==1 && OPENASC_GENERAL_IO!=FW_DRIVER_V2) ||
       m->from_addr!=id.gateway || m->flags) return GI_IGNORE;
    /* Only the page stream is shared. In particular BEGIN (which erases
     * the manifest), FINISH, ENTER and RUN are always directed. */
    if(m->to_addr!=id.target && !(l->group && !m->to_addr &&
       (m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE))) return GI_IGNORE;
    if(m->cmd==WMV_ENTER_BOOT || m->cmd==WMV_RUN_IMAGE) {
        if(!gi_control_valid(m) || m->data[1]!=OPENASC_GENERAL_IO ||
           fw_get(m->data+2)!=id.session) return GI_IGNORE;
        if(m->cmd==WMV_RUN_IMAGE) {
            if(l->state!=GI_VERIFIED) return GI_IGNORE;
            /* Check the committed manifest and flash once more at launch. */
            if(!fw_bootable(OPENASC_GENERAL_IO)) { l->state=GI_WAIT; return GI_IGNORE; }
            return GI_LAUNCH;
        }
        gi_reply(reply,id,WMV_BOOT_READY,OPENASC_GENERAL_IO);
        return GI_REPLY;
    }
    if(m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE) {
        if(l->state!=GI_RECEIVING || l->pages.address!=id.target ||
           !handle_page(&l->pages,m,reply)) return GI_IGNORE;
        if(!l->pages.session) l->state=GI_WAIT;
        return GI_REPLY;
    }
    if((m->cmd!=WMV_BEGIN_IMAGE && m->cmd!=WMV_FINISH_IMAGE) || m->length!=15 ||
       fw_get(m->data)!=id.session || m->data[4]!=OPENASC_GENERAL_IO ||
       fw_get(m->data+11)!=gi_crc(m)) return GI_IGNORE;
    size=((uint32_t)m->data[5]+((uint32_t)m->data[6]<<8))*2;
    crc=fw_get(m->data+7);
    status=m->cmd==WMV_BEGIN_IMAGE ? begin(l,id,size,crc) : finish(l,size,crc);
    reply->from_addr=id.target; reply->to_addr=id.gateway; reply->flags=0;
    reply->cmd=WMV_IMAGE_RESULT; reply->length=15;
    fw_put(reply->data,id.session); reply->data[4]=OPENASC_GENERAL_IO;
    reply->data[5]=m->cmd; reply->data[6]=status;
    fw_put(reply->data+7,crc); fw_put(reply->data+11,gi_crc(reply));
    return GI_REPLY;
}
