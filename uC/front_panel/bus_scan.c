/* SPDX-License-Identifier: GPL-3.0-or-later
 * One foreground scan, retained as an immutable snapshot during USB pagination.
 * This code cannot enter, clear or acknowledge a maintenance hold.
 */
#include "bus_scan.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/bus_commands.h"
#include "../wmv_bus/compatibility.h"

#define SCAN_MS 3500u
static struct {
    uint32_t nonce,start;
    uint8_t rows[SCAN_CAPACITY][SCAN_RECORD];
    uint8_t revisions[SCAN_CAPACITY],answered[(SCAN_CAPACITY+7)/8];
    uint8_t count,flags,limit,queries,collecting,check;
} scan;

static uint8_t find_or_add(uint8_t address,uint8_t family)
{
    uint8_t i,*row;
    if(!address || address==255 || address>=scan.limit) scan.flags|=SCAN_CHANGED;
    if(!address || address==255) return SCAN_CAPACITY;
    for(i=0;i<scan.count;i++) {
        row=scan.rows[i];
        if(row[0]!=address) continue;
        if(row[1]!=family) row[3]|=UNIT_CONFLICT;
        return i;
    }
    if(scan.count>=SCAN_CAPACITY) { scan.flags|=SCAN_OVERFLOW; return SCAN_CAPACITY; }
    row=scan.rows[scan.count];
    row[0]=address; row[1]=family;
    return scan.count++;
}

void scan_observe(const wmv_message *m)
{
    uint8_t i,*row;
    const uint8_t *info=m->data+4;
    if(!scan.collecting || m->flags || m->from_addr==bus_get_address()) return;
    if(m->cmd==BUS_CMD_PING && !m->to_addr && m->length) {
        i=find_or_add(m->from_addr,m->data[0]);
        if(i<SCAN_CAPACITY) scan.rows[i][3]|=UNIT_FRESH;
    } else if(m->cmd==WMV_UNIT_INFO && m->to_addr==bus_get_address() &&
              (m->length==4+SCAN_RECORD || (scan.check && m->length==4+SCAN_RECORD+1)) &&
              fw_get(m->data)==scan.nonce &&
              info[0]==m->from_addr && info[1] && !(info[3]&0xf0)) {
        i=find_or_add(info[0],info[1]);
        if(i==SCAN_CAPACITY) return;
        row=scan.rows[i];
        if((row[3]&UNIT_INFO) && (row[2]!=info[2] || (row[3]&15)!=info[3] ||
           memcmp(row+4,info+4,4))) row[3]|=UNIT_CONFLICT;
        /* Replies may arrive in either order. An ordinary reply must
         * never erase a revision. Even an explicit 0 is an answer. */
        if(m->length==4+SCAN_RECORD+1) {
            uint8_t bit=1u<<(i%8);
            if((scan.answered[i/8]&bit) && scan.revisions[i]!=info[SCAN_RECORD])
                row[3]|=UNIT_CONFLICT;
            scan.answered[i/8]|=bit;
            scan.revisions[i]=info[SCAN_RECORD];
        }
        row[2]=info[2];
        row[3]=(row[3]&UNIT_CONFLICT)|UNIT_INFO|UNIT_FRESH|info[3];
        memcpy(row+4,info+4,4);
    }
}

void scan_poll(uint32_t now,uint8_t locked)
{
    uint32_t elapsed;
    if(!scan.collecting) return;
    if(locked || !bus_allowed_to_send() || scan.limit!=bus_get_device_count()) {
        scan.collecting=0; scan.flags|=SCAN_CHANGED;
        return;
    }
    elapsed=now-scan.start;
    if(elapsed>=SCAN_MS) {
        if(!scan.queries || (scan.check && scan.queries<2)) scan.flags|=SCAN_INCOMPLETE;
        scan.collecting=0;
    } else if(scan.queries<(scan.check ? 4 : 2) &&
              elapsed>=scan.queries*(scan.check ? 750u : 1500u) && bus_tx_available()>1) {
        /* Leave DISCOVER at 0 and 1500 ms for earlier WMV2 applications. */
        uint8_t cmd=scan.check && (scan.queries&1) ? WMV_QUERY_VERSION : WMV_DISCOVER;
        uint8_t data[4];
        fw_put(data,scan.nonce);
        if(bus_add_tx_message(bus_get_address(),0,0,cmd,4,data)==WMV_OK)
            ++scan.queries;
    }
}

static void start_scan(uint32_t now,uint32_t nonce,uint8_t check)
{
    uint8_t addr;
    memset(&scan,0,sizeof scan);
    scan.nonce=nonce; scan.start=now; scan.limit=bus_get_device_count(); scan.check=check;
    wmv_identity(scan.rows[0]);
    if(check) scan.revisions[0]=wmv_compat_revision(scan.rows[0][1],scan.rows[0][2]);
    scan.rows[0][3]|=UNIT_LOCAL|UNIT_FRESH|UNIT_INFO;
    scan.count=1;
    /* Look up by address, including sparse stations above address 25. */
    for(addr=1;addr<255;addr++) {
        const bus_struct_ping_status *peer=bus_ping_get_ping_data(addr-1);
        if(peer->addr && (peer->flags&(1u<<PING_FLAG_DEV_PRESENT)) && addr!=bus_get_address())
            find_or_add(addr,peer->device_type);
    }
    scan.collecting=1;
}

void scan_request(const uint8_t *p,uint8_t n,uint8_t *out,uint32_t now,uint8_t locked)
{
    wmv_stats stats;
    uint8_t check=n==SCAN_REQUEST && (p[1]==SCAN_START_CHECK || p[1]==SCAN_READ_CHECK);
    uint8_t start=n==SCAN_REQUEST && (p[1]==SCAN_START || p[1]==SCAN_START_CHECK);
    memset(out,0,SCAN_REPLY);
    out[0]=FW_BUS_VERSION; out[1]=SCAN_INVALID;
    if(n==SCAN_REQUEST && p[0]==FW_BUS_VERSION && fw_get(p+2) &&
       fw_crc(p,n-4)==fw_get(p+n-4) &&
       ((start && !p[6]) || p[1]==SCAN_READ || p[1]==SCAN_READ_CHECK)) {
        uint8_t cursor=p[6];
        memcpy(out+2,p+2,4); out[6]=bus_get_address(); out[7]=bus_get_device_count();
        out[8]=cursor;
        if(locked) out[1]=SCAN_HELD;
        else if(!bus_allowed_to_send()) out[1]=SCAN_OFFLINE;
        else {
            if(start) start_scan(now,fw_get(p+2),check);
            scan_poll(now,0);
            if(scan.check==check && scan.nonce==fw_get(p+2) && cursor<scan.count) {
                out[1]=scan.collecting ? SCAN_LISTENING : SCAN_READY;
                out[9]=scan.count; out[10]=scan.flags;
                if(scan.limit!=out[7] || scan.rows[0][0]!=out[6]) out[10]|=SCAN_CHANGED;
                if(bus_ping_capacity_exceeded()) out[10]|=SCAN_OVERFLOW;
                if(!scan.collecting) {
                    uint8_t i,count=cursor+1<scan.count ? 2 : 1;
                    memcpy(out+SCAN_OFFSET,scan.rows[cursor],count*SCAN_RECORD);
                    if(check) for(i=0;i<count;i++) {
                        if(!(scan.rows[cursor+i][3]&UNIT_CONFLICT))
                            out[SCAN_REVISION_OFFSET+i]=scan.revisions[cursor+i];
                    }
                }
            }
        }
    }
    bus_get_statistics(&stats);
    gw_set_index(out+27,stats.bad_checksum); gw_set_index(out+29,stats.uart_errors);
    gw_set_index(out+31,stats.rx_full);
    if(!check) gw_set_index(out+SCAN_REVISION_OFFSET,stats.sync_losses);
    fw_put(out+35,fw_crc(out,35));
}
