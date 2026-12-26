/* SPDX-License-Identifier: GPL-3.0-or-later
 * Foreground WMV gateway. Requests never expose arbitrary WMV operations,
 * flash addresses or a force-release path to the host.
 */
#include "gateway.h"
#include "../bootloader/bus_pages.h"
#include "../bootloader/scan_protocol.h"
#include "../wmv_bus/bus_commands.h"
#include "../wmv_bus/compatibility.h"

static uint32_t member(const gw_state *g,uint8_t address)
{
    uint8_t i;
    for(i=0;i<g->count;i++) if(g->roster[i]==address) return UINT32_C(1)<<i;
    return 0;
}
static uint8_t due(uint32_t now,uint32_t when) { return (int32_t)(now-when)>=0; }
/* Check for unlisted older WMV2 devices that know DISCOVER but neither
 * send periodic PINGs nor understand GROUP_PROBE. An ordinary reply can
 * reject an incomplete roster, never satisfy a group capability check. */
static uint32_t inventory_nonce(uint32_t session)
{
    return session==UINT32_MAX ? 1u : session+1u;
}
static void advance(gw_state *g,uint8_t phase,uint32_t now)
{
    g->phase=phase; g->last_progress=g->repeat=now; g->attempts=0;
    g->pending=(phase>=GW_IDENTIFY && phase<=GW_RUN && phase!=GW_WRITE) ?
               g->targets&~g->running : 0;
}
static uint8_t targets_master(const gw_state *g)
{
    return g->profile==FW_DRIVER_V2 && (g->targets&GW_DRIVER_MASTER);
}
static uint8_t extended_hold(const gw_state *g)
{
    return targets_master(g) || (g->saved.id.target==GW_GROUP_TARGET ?
           g->profile>FW_GENIO_SK3W : g->saved.id.target>25);
}
static uint8_t first_target(const gw_state *g)
{
    uint8_t address=gw_first_address(g->profile);
    uint32_t bits=g->pending;
    if(!bits) return 0;
    /* Admit and restart the SYNC provider after the followers. */
    if(g->profile==FW_DRIVER_V2 && bits==GW_DRIVER_MASTER) return 1;
    while(!(bits&1u)) { ++address; bits>>=1; }
    return address;
}
/* Prove every selected board separately. Admission and launch are unicast,
 * so wait for the current address before moving on. Commits accept replies
 * in any order and never count the same node twice. */
static uint8_t confirmed_target(gw_state *g,uint32_t target,uint32_t now)
{
    g->pending&=~target;
    g->last_progress=now;
    if(g->phase!=GW_COMMIT) { g->attempts=0; g->repeat=now; }
    return !g->pending;
}
static void restore(gw_state *g,uint32_t now)
{
    g->confirmed=member(g,g->saved.id.gateway);
    g->required=(UINT32_C(1)<<g->count)-1;
    g->chunk=gw_chunks(g->size);
    advance(g,GW_RESTORE,now);
}
static uint8_t save(gw_state *g,uint8_t mode,uint32_t now)
{
    gw_record r=g->saved;
    r.checkpoint=mode;
    if(!gw_persist(&r)) {
        g->error=GW_STORAGE;
        advance(g,GW_FAILED,now);
        return 0;
    }
    g->saved=r;
    return 1;
}
static void fail(gw_state *g,uint8_t reason,uint8_t detail,uint32_t now)
{
    g->error=reason; g->detail=detail;
    if(g->saved.checkpoint==GW_LOCKED) {
        /* A busy participant can have written its hold before sending HELD.
         * Keep the whole roster and commit the abort before releasing anyone. */
        if(!save(g,GW_CANCELLING,now)) return;
        g->confirmed=member(g,g->saved.id.gateway);
        advance(g,GW_CANCEL,now);
    } else advance(g,GW_FAILED,now);
}
static uint8_t first_missing(const gw_state *g)
{
    uint8_t i;
    if(g->pending) return first_target(g);
    for(i=0;i<g->count;i++)
        if((g->required & ~g->confirmed) & (UINT32_C(1)<<i)) return g->roster[i];
    return 0;
}
static uint8_t open_transfer(gw_state *g,uint8_t address,uint8_t slots,uint32_t now,
                             const uint8_t *p,uint8_t n)
{
    uint8_t i,j,count,found=0,highest=0;
    uint8_t isolated=p[1]==GW_OPEN_ISOLATED || p[1]==GW_OPEN_GROUP_ISOLATED;
    uint8_t group=p[1]==GW_OPEN_GROUP || p[1]==GW_OPEN_GROUP_ISOLATED,offset=group ? 19 : 16;
    uint32_t identity,size,targets,listed=0;
    gw_record record=g->saved;
    if(n<offset+6 || n>offset+4+GW_ROSTER || !fw_get(p+2)) return GW_INVALID;
    if(FW_IS_SERIAL(p[7]) && !isolated) return GW_ISOLATION_REQUIRED;
    count=n-offset-4; size=fw_get(p+8);
    targets=group ? gw_mask(p+16) : gw_profile_bit(p[7],p[6]);
    if(group ? p[6]!=GW_GROUP_TARGET || !gw_group_valid(p[7],targets) :
               !gw_target_valid(p[7],p[6])) return GW_INVALID;
    if(size<6 || size%2 || size>gw_image_limit(p[7])) return GW_INVALID;
    if(!address || slots<=address || (!group && slots<=p[6])) return GW_OFFLINE;
    for(i=0;i<count;i++) {
        uint8_t a=p[offset+i];
        if(!a || a>=slots) return GW_ROSTER_ERROR;
        if(a==address) found=1;
        if(a>highest) highest=a;
        listed|=gw_profile_bit(p[7],a);
        for(j=0;j<i;j++) if(a==p[offset+j]) return GW_ROSTER_ERROR;
    }
    if(!found || (targets&listed)!=targets || (targets&gw_profile_bit(p[7],address))) return GW_ROSTER_ERROR;
    identity=fw_crc(p+6,n-10);
    if(record.checkpoint || gw_probing(g)) {
        if(record.id.gateway!=address || record.id.target!=p[6] || record.identity!=identity)
            return GW_CONFLICT;
        if(g->phase!=GW_FAILED && g->phase!=GW_IDLE) { g->last_usb=now; return GW_OK; }
    } else {
        if(!gw_local_safe()) return GW_UNSAFE;
        i=gw_unlisted(p+offset,count);
        if(i) { g->detail=i; return GW_UNKNOWN_NODE; }
        record.id.gateway=address; record.id.session=fw_get(p+2);
        record.id.target=p[6]; record.identity=identity;
    }
    memset(g,0,sizeof *g);
    g->isolated=isolated; g->saved=record; g->last_usb=now; g->profile=p[7]; g->size=size; g->crc=fw_get(p+12);
    memcpy(g->roster,p+offset,count); g->count=count;
    g->targets=targets; g->highest=highest;
    g->required=(UINT32_C(1)<<count)-1;
    g->confirmed=member(g,address);
    if(record.checkpoint==GW_ARMED)
        for(i=0;i<count;i++) if(targets&gw_profile_bit(g->profile,g->roster[i])) g->required&=~(UINT32_C(1)<<i);
    if(record.checkpoint==GW_CANCELLING) {
        g->error=GW_INTERRUPTED;
        advance(g,GW_CANCEL,now);
    } else advance(g,record.checkpoint==GW_RELEASING ? GW_RELEASE : GW_HOLD,now);
    g->next_tx=g->next_hold=now;
    return GW_OK;
}

void gw_request(gw_state *g,uint8_t address,uint8_t slots,uint32_t now,const uint8_t *p,
                uint8_t n,uint8_t out[GW_REPLY])
{
    uint8_t i,err=GW_INVALID;
    memset(out,0,GW_REPLY);
    if(n>=10 && n<=50 && p[0]==FW_BUS_VERSION && fw_crc(p,n-4)==fw_get(p+n-4)) {
        if(p[1]==GW_OPEN || p[1]==GW_OPEN_GROUP ||
           p[1]==GW_OPEN_ISOLATED || p[1]==GW_OPEN_GROUP_ISOLATED) err=open_transfer(g,address,slots,now,p,n);
        else if(g->phase!=GW_IDLE && fw_get(p+2)==g->saved.id.session) {
            if(p[1]==GW_POLL && n==10) err=GW_OK;
            if(p[1]==GW_DATA && n==44 && g->phase==GW_WRITE && g->part==0 &&
               gw_index(p+6)==g->chunk && g->chunk<gw_chunks(g->size)) {
                memcpy(g->block,p+8,GW_BLOCK);
                if(!(g->chunk%8)) g->page_crc=UINT32_MAX;
                for(i=0;i<GW_BLOCK;i++) g->page_crc=fw_crc_byte(g->page_crc,g->block[i]);
                g->part=1;
                err=GW_OK;
            }
            if(!err) g->last_usb=now;
        }
    }
    out[0]=FW_BUS_VERSION; out[1]=err ? GW_FAILED : g->phase;
    out[2]=g->saved.id.target; out[3]=g->profile;
    fw_put(out+4,g->saved.id.session); gw_set_index(out+8,g->chunk);
    out[10]=g->phase==GW_WRITE && !g->part;
    out[11]=g->count;
    for(i=0;i<g->count;i++) if(g->confirmed&(UINT32_C(1)<<i)) ++out[12];
    out[13]=err ? err : (g->phase==GW_FAILED ? g->error : GW_OK);
    out[14]=g->detail ? g->detail : first_missing(g);
    out[15]=g->saved.checkpoint;
    if(n>=4) memcpy(out+16,p+n-4,4);
    if(!err && g->phase==GW_DONE) fw_put(out+20,g->crc);
    else if(g->saved.id.target==GW_GROUP_TARGET) fw_put(out+20,g->targets);
    fw_put(out+24,fw_crc(out,24));
}

void gw_receive(gw_state *g,const wmv_message *m,uint32_t now)
{
    const wmv_update_scope id=g->saved.id;
    const uint8_t group=id.target==GW_GROUP_TARGET;
    uint32_t bit,target;
    if(g->phase==GW_FAILED || g->phase==GW_IDLE || m->flags) return;
    bit=member(g,m->from_addr);
    target=g->targets&gw_profile_bit(g->profile,m->from_addr);
    if(gw_probing(g)) {
        /* No persistent hold until even a manually entered roster has
         * proved it can participate. Some boards never send a PING. */
        if(m->cmd==WMV_UNIT_INFO && m->to_addr==id.gateway && m->length==4+SCAN_RECORD &&
           m->data[4]==m->from_addr && m->data[5]) {
            if(fw_get(m->data)!=id.session) {
                if((group || extended_hold(g)) && !bit && fw_get(m->data)==inventory_nonce(id.session))
                    fail(g,GW_UNKNOWN_NODE,m->from_addr,now);
                return;
            }
            if(!bit) fail(g,GW_UNKNOWN_NODE,m->from_addr,now);
            else if(FW_IS_SERIAL(m->data[6]) && !g->isolated)
                fail(g,GW_ISOLATION_REQUIRED,m->from_addr,now);
            else if(!(m->data[7]&UNIT_HOLD)) fail(g,GW_MISSING,m->from_addr,now);
            else if(extended_hold(g) && !(m->data[7]&UNIT_GROUP_EXTENDED))
                fail(g,GW_GROUP_UNSUPPORTED,m->from_addr,now);
            else if(targets_master(g) && !!(m->data[7]&UNIT_MASTER)!=(m->from_addr==1))
                fail(g,GW_WRONG_TARGET,m->from_addr,now);
            else if(targets_master(g) && m->from_addr==1 &&
                    (m->data[7]&(UNIT_GROUP_MASTER|UNIT_GROUP_LOADER|UNIT_IMAGE))!=
                    (UNIT_GROUP_MASTER|UNIT_GROUP_LOADER|UNIT_IMAGE))
                fail(g,GW_GROUP_UNSUPPORTED,1,now);
            else if(group && (!(m->data[7]&UNIT_GROUP_HOLD) ||
                    (target && (m->data[7]&(UNIT_GROUP_LOADER|UNIT_IMAGE))!=(UNIT_GROUP_LOADER|UNIT_IMAGE))))
                fail(g,GW_GROUP_UNSUPPORTED,m->from_addr,now);
            else if(target && (m->data[6]!=g->profile ||
                    ((group || extended_hold(g) || g->profile>FW_GENIO_SK3W) &&
                     wmv_compat_index(m->data[5],m->data[6])==WMV_COMPAT_COUNT) ||
                    !(m->data[7]&UNIT_LOADER) ||
                    ((m->data[7]&UNIT_MASTER) && !targets_master(g))))
                fail(g,GW_WRONG_TARGET,m->from_addr,now);
            else g->confirmed|=bit;
        } else if(!bit && m->cmd==BUS_CMD_PING) fail(g,GW_UNKNOWN_NODE,m->from_addr,now);
        return;
    }
    if(!g->saved.checkpoint) return;
    if(!bit && (m->cmd==BUS_CMD_PING || m->cmd==WMV_HELD) &&
       g->phase<GW_RELEASE) {
        fail(g,GW_UNKNOWN_NODE,m->from_addr,now);
        return;
    }
    if(!bit || m->to_addr!=id.gateway) return;
    if(gi_control_valid(m) && fw_get(m->data+2)==id.session) {
        if(m->data[1]==id.target &&
           ((g->phase==GW_HOLD && m->cmd==WMV_HELD) ||
            (g->phase==GW_RESTORE && m->cmd==WMV_REPLAYED) ||
            ((g->phase==GW_RELEASE || g->phase==GW_CANCEL) && m->cmd==WMV_RELEASED)))
            g->confirmed|=bit;
        if(!g->attempts || !target || m->from_addr!=first_target(g)) return;
        if(g->phase==GW_IDENTIFY && m->cmd==WMV_IDENTIFIED) {
            if(m->data[1]!=g->profile) fail(g,GW_WRONG_TARGET,m->from_addr,now);
            else if(gw_local_safe() && confirmed_target(g,target,now) && save(g,GW_ARMED,now))
                advance(g,GW_ENTER,now);
        }
        if(m->data[1]!=g->profile) return;
        if(g->phase==GW_ENTER && m->cmd==WMV_BOOT_READY && confirmed_target(g,target,now))
            advance(g,GW_BEGIN,now);
        return;
    }
    if(!g->attempts || !(target&g->pending) || m->length!=15 || fw_get(m->data)!=id.session ||
       (g->phase!=GW_COMMIT && m->from_addr!=first_target(g))) return;
    if(m->cmd==WMV_APP_READY && (g->phase==GW_RUN || (g->phase==GW_ENTER && g->recovering)) &&
       fw_get(m->data+11)==gi_crc(m)) {
        if(m->data[4]!=g->profile || gw_index(m->data+5)!=g->size/2 || fw_get(m->data+7)!=g->crc) {
            fail(g,GW_INSTALLED_MISMATCH,m->from_addr,now);
            return;
        }
        g->running|=target;
        if(confirmed_target(g,target,now)) {
            if(g->running==g->targets) restore(g,now);
            else advance(g,GW_BEGIN,now); /* Mixed recovery: rewrite only the boards still in boot. */
        }
    } else if(m->cmd==WMV_IMAGE_RESULT && m->data[4]==g->profile && fw_get(m->data+7)==g->crc &&
       fw_get(m->data+11)==gi_crc(m) &&
       ((g->phase==GW_BEGIN && m->data[5]==WMV_BEGIN_IMAGE) ||
        (g->phase==GW_FINISH && m->data[5]==WMV_FINISH_IMAGE))) {
        if(m->data[6]) fail(g,GW_FLASH_ERROR,group ? m->from_addr : m->data[6],now);
        else if(confirmed_target(g,target,now)) advance(g,g->phase==GW_BEGIN ? GW_WRITE : GW_RUN,now);
    } else if(m->cmd==WMV_PAGE_RESULT && g->phase==GW_COMMIT &&
              gw_index(m->data+4)==g->chunk/8-1 && fw_crc(m->data,11)==fw_get(m->data+11)) {
        if(m->data[6]==WRITTEN && fw_get(m->data+7)==~g->page_crc) {
            if(!confirmed_target(g,target,now)) return;
            g->retries=0;
            advance(g,g->chunk==gw_chunks(g->size) ? GW_FINISH : GW_WRITE,now);
        } else if((m->data[6]==MISSING || m->data[6]==BAD_CRC) && ++g->retries<=3) {
            /* Healthy targets ignore old fragments and reconfirm their last
             * committed page without another erase when the commit repeats. */
            g->chunk-=8; advance(g,GW_WRITE,now);
        } else fail(g,GW_FLASH_ERROR,group ? m->from_addr : m->data[6],now);
    }
}

void gw_poll(gw_state *g,uint32_t now,uint8_t slots)
{
    wmv_update_scope id=g->saved.id;
    wmv_message m;
    const uint8_t group=id.target==GW_GROUP_TARGET;
    uint8_t cmd=0,all=(g->confirmed&g->required)==g->required;
    if(g->phase==GW_IDLE || g->phase>=GW_DONE) return;
    if(g->phase<GW_RELEASE && now-g->last_usb>5000u) {
        fail(g,GW_INTERRUPTED,0,now); return;
    }
    if(g->phase<GW_RELEASE && (!gw_local_safe() || slots<=g->highest)) {
        fail(g,slots ? GW_UNSAFE : GW_OFFLINE,0,now); return;
    }
    if(g->phase==GW_HOLD && all && g->attempts>=2 && now-g->last_progress>=800u && gw_idle()) {
        if(gw_probing(g)) {
            if(!save(g,GW_LOCKED,now)) return;
            g->confirmed=member(g,id.gateway);
            advance(g,GW_HOLD,now);
            return;
        }
        /* After admission the target can be in either the boot section or
         * a held application. A response to RUN proves verified launch. */
        g->recovering=g->saved.checkpoint==GW_ARMED;
        advance(g,g->recovering ? GW_ENTER : GW_IDENTIFY,now);
    }
    if(g->phase==GW_RESTORE && all) {
        if(!save(g,GW_RELEASING,now)) return;
        g->confirmed=member(g,id.gateway);
        advance(g,GW_RELEASE,now); all=0;
    }
    if((g->phase==GW_RELEASE || g->phase==GW_CANCEL) && gw_idle() && all && g->attempts>=3) {
        if(!save(g,GW_CLEAR,now)) return;
        advance(g,g->phase==GW_CANCEL ? GW_FAILED : GW_DONE,now);
        return;
    }
    if(now-g->last_progress>(gw_probing(g) ? 3500u : 15000u)) {
        if(g->phase>=GW_RELEASE) {
            g->detail=first_missing(g); g->error=GW_TIMEOUT;
            advance(g,GW_FAILED,now);
        } else fail(g,(group || extended_hold(g)) && gw_probing(g) ? GW_GROUP_UNSUPPORTED :
                    g->phase==GW_HOLD ? GW_MISSING : GW_TIMEOUT,first_missing(g),now);
        return;
    }
    if(!slots || !due(now,g->next_tx) || !gw_idle()) return;
    memset(&m,0,sizeof m);
    if(g->phase>=GW_IDENTIFY && g->phase<=GW_RUN && due(now,g->next_hold)) {
        if(group) wmv_group_hold(&m,id,g->profile,g->targets);
        else wmv_control(&m,id,0,WMV_HOLD_ALL,id.target);
        if(gw_send(&m)) g->next_hold=now+1500u;
        return;
    }
    if(!due(now,g->repeat)) return;
    switch(g->phase) {
    case GW_HOLD:
        if(gw_probing(g)) {
            /* Legacy peers cannot hold address 1 or high pickup addresses.
             * Check the master loader and all peers before persisting a hold. */
            uint8_t probe=group || extended_hold(g);
            if(g->attempts>=(probe ? 4 : 3)) return;
            m.from_addr=id.gateway; m.length=4;
            m.cmd=probe && g->attempts ? WMV_GROUP_PROBE : WMV_DISCOVER;
            fw_put(m.data,probe && !g->attempts ? inventory_nonce(id.session) : id.session);
        } else if(group) wmv_group_hold(&m,id,g->profile,g->targets);
        else cmd=WMV_HOLD_ALL;
        break;
    case GW_RESTORE: cmd=WMV_RESTORE; break;
    case GW_RELEASE: cmd=WMV_RELEASE_ALL; break;
    case GW_CANCEL: cmd=WMV_CANCEL_HOLD; break;
    case GW_IDENTIFY: cmd=WMV_IDENTIFY; break;
    case GW_ENTER: cmd=g->recovering && !(g->attempts&1u) ? WMV_RUN_IMAGE : WMV_ENTER_BOOT; break;
    case GW_RUN: cmd=WMV_RUN_IMAGE; break;
    case GW_BEGIN: case GW_FINISH:
        m.cmd=g->phase==GW_BEGIN ? WMV_BEGIN_IMAGE : WMV_FINISH_IMAGE;
        m.from_addr=id.gateway; m.to_addr=first_target(g); m.length=15;
        fw_put(m.data,id.session); m.data[4]=g->profile;
        gw_set_index(m.data+5,g->size/2); fw_put(m.data+7,g->crc);
        fw_put(m.data+11,gi_crc(&m));
        break;
    case GW_WRITE:
        if(!g->part) return;
        m.from_addr=id.gateway; m.to_addr=group ? 0 : id.target; m.length=15; m.cmd=WMV_FRAGMENT;
        fw_put(m.data,id.session); gw_set_index(m.data+4,g->chunk/8);
        m.data[6]=(g->chunk%8)*4+g->part-1;
        memcpy(m.data+7,g->block+(g->part-1)*8,8);
        break;
    case GW_COMMIT:
        m.from_addr=id.gateway; m.to_addr=group ? 0 : id.target; m.length=14; m.cmd=WMV_COMMIT_PAGE;
        fw_put(m.data,id.session); gw_set_index(m.data+4,g->chunk/8-1);
        fw_put(m.data+6,~g->page_crc); fw_put(m.data+10,fw_crc(m.data,10));
        break;
    default: return;
    }
    if(cmd) {
        uint8_t directed=cmd==WMV_ENTER_BOOT || cmd==WMV_RUN_IMAGE || cmd==WMV_IDENTIFY;
        wmv_control(&m,id,directed ? first_target(g) : 0,cmd,directed ? g->profile : id.target);
    }
    if(!gw_send(&m)) return;
    /* Timer2 also gates actual transmission after a delayed slot. */
    g->next_tx=now+((uint32_t)(slots*4u+1u)*2000u+7432u)/7433u;
    if(g->phase==GW_WRITE) {
        g->last_progress=now;
        if(++g->part==5) {
            g->part=0; ++g->chunk;
            if(!(g->chunk%8)) advance(g,GW_COMMIT,now);
        }
    } else {
        ++g->attempts;
        g->repeat=now+(g->phase==GW_COMMIT ? 500u : 300u);
        if(g->phase==GW_HOLD) g->next_hold=now+1500u;
    }
}
