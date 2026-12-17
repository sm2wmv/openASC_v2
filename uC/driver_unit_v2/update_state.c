/* SPDX-License-Identifier: GPL-3.0-or-later
 * A held Driver V2 saves the complete logical receive state, including both
 * TX/RX banks. A normal cold boot must never pick up an old relay snapshot.
 */
#include "main.h"
#include "bootloader/general_io_hold.h"
#include <avr/io.h>
#include <avr/eeprom.h>
#include <string.h>

typedef struct {
    uint8_t format, address, gateway, target, polarity, type;
    uint32_t session;
    driver_status_struct contacts;
    uint32_t crc;
} saved_state;
#define SNAPSHOT (GI_RECORD-sizeof(saved_state))
typedef char check_driver_layout[sizeof(driver_status_struct)==107 ? 1 : -1];
uint8_t driver_frozen;
static uint8_t captured,restarted,applied;
static uint16_t settle;

void driver_hold_resume(void) { restarted=driver_frozen=1; }
void driver_hold_end(void)
{
    driver_frozen=captured=restarted=applied=0;
    settle=0;
}
void driver_hold_tick(uint16_t elapsed) { settle=elapsed>=settle ? 0 : settle-elapsed; }

static uint8_t valid(saved_state *s,wmv_update_scope id)
{
    eeprom_read_block(s,SNAPSHOT,sizeof *s);
    return s->format==1 && s->address==bus_get_address() && s->session==id.session &&
           s->gateway==id.gateway && s->target==id.target && s->polarity==ptt_polarity &&
           s->type==(PINF&0x80) && fw_crc((uint8_t *)s,offsetof(saved_state,crc))==s->crc;
}
uint8_t driver_hold_capture(wmv_update_scope id)
{
    saved_state s;
    if(ptt_status_current) return 0;
    if(captured) return 1;
    if(!restarted) {
        driver_frozen=1;
        s.format=1; s.address=bus_get_address(); s.gateway=id.gateway; s.target=id.target;
        s.session=id.session; s.polarity=ptt_polarity; s.type=PINF&0x80;
        s.contacts=driver_status;
        s.crc=fw_crc((uint8_t *)&s,offsetof(saved_state,crc));
        eeprom_write_block(&s,SNAPSHOT,sizeof s);
        driver_poll_ptt(PINA);
    }
    if(!valid(&s,id) || ptt_status_current) return 0;
    if(!restarted && memcmp(&s.contacts,&driver_status,sizeof driver_status)) return 0;
    captured=1;
    return 1;
}
uint8_t driver_hold_restore(wmv_update_scope id)
{
    saved_state s;
    if(ptt_status_current || !valid(&s,id)) return 0;
    if(restarted && !applied) {
        if(!driver_stage_begin()) return 0;
        driver_status=s.contacts;
        driver_poll_ptt(PINA);
        if(!driver_stage_apply()) return 0;
        applied=1; settle=200;
        return 0;
    }
    return !settle && !memcmp(&s.contacts,&driver_status,sizeof driver_status);
}
