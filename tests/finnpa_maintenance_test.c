/* SPDX-License-Identifier: GPL-3.0-or-later
 * Live FinnPA hold policy with the actual WMV queues and persistent receipt. */
#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/main.h"
#include "amplifiers/finnpa/ctrl_board/ext_control.h"
#include "amplifiers/finnpa/ctrl_board/motor_control.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/discovery.h"
#include "wmv_bus/passive_hold.h"
#include "wmv_bus/update_frames.h"
#include <stdio.h>
uint8_t PORTL,PORTD,PORTG,PORTJ,PORTC,PORTE,PINA,PINK,PINE,PING;
unsigned short a2dConvert10bit(unsigned char channel) { return channel ? 300 : 600; }
void bus_port_poll(void) {}
void bus_port_init(void) {}
static const wmv_update_scope id={0x12345678,7,1}, other={42,7,1};
static void boot(void)
{
    memset(&bus_instance,0,sizeof bus_instance);
    PINA=PINK=PINE=PING=255;
    controller_init();
    bus_set_address(BUS_ADDR); bus_init(); bus_set_is_master(0,25);
    passive_hold_init();
    bus_instance.device_count=25; bus_instance.synchronized=1;
}
static void reset(void) { ee_legacy(); boot(); assert(finnpa_maintenance_idle()); }
static void poll(void) { controller_poll(5,1); controller_poll(5,1); }
static void mains(void)
{
    wmv_message m={7,BUS_ADDR,0,0,BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,1,{0}};
    bus_parse_message(&m);
}
static void check_off(void)
{
    assert(!main_status.amp_flags && main_status.amp_op_status==AMP_OP_STATUS_OFF);
    assert(!(PORTJ&0x69) && !(PORTE&0x40) && !(PORTL&0xfc) && !(PORTD&0x30));
}
static void available(uint8_t expected)
{
    uint8_t row[SCAN_RECORD];
    wmv_identity(row);
    assert(row[0]==13 && row[1]==DEVICE_ID_AMP_CTRL_BOARD && !row[2]);
    assert(row[3]==(expected ? UNIT_HOLD : 0));
}
static void control(wmv_update_scope scope,uint8_t cmd,uint8_t reply)
{
    wmv_message m={0};
    wmv_control(&m,scope,0,cmd,scope.target);
    bus_parse_message(&m);
    if(reply) {
        const wmv_message *r=&bus_instance.tx[bus_instance.tx_head];
        assert(bus_instance.tx_count==1 && r->cmd==reply && gi_control_valid(r));
        assert(r->from_addr==BUS_ADDR && r->to_addr==scope.gateway &&
               r->data[1]==scope.target && fw_get(r->data+2)==scope.session);
        assert(wmv_cancel_tx_head(&bus_instance));
    } else assert(!bus_instance.tx_count);
}
static void idle_checks(void)
{
    wmv_message operate={7,BUS_ADDR,0,0,BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,1,{0}};
    reset(); available(1);
    mains(); available(0);
    control(id,WMV_HOLD_ALL,0);
    assert(!passive_hold_active() && (PORTJ&0x20));
    bus_parse_message(&operate);
    control(id,WMV_HOLD_ALL,0);
    assert((PORTJ&0x60)==0x60);
    control(id,WMV_CANCEL_HOLD,WMV_RELEASED);
    reset();
    PING&=~0x20; available(0); control(id,WMV_HOLD_ALL,0); PING|=0x20;
    PINA&=~1; available(0); control(id,WMV_HOLD_ALL,0); PINA|=1;
    assert(!passive_hold_active());
    assert(presets_save(0,0,1,333,555)); available(0); control(id,WMV_HOLD_ALL,0);
    while(presets_busy()) { ee_busy=0; presets_poll(); }
    available(1);
    PINA&=~2; poll(); PINA&=~0x80; poll();
    assert(motor_control_result(0)==MOTOR_MOVING);
    available(0); control(id,WMV_HOLD_ALL,0);
    PINA|=0x80; poll(); available(1);
}
static void protect(void)
{
    uint8_t before[4080];
    unsigned writes;
    wmv_message tune={7,BUS_ADDR,0,3,BUS_CMD_AMPLIFIER_TUNE,4,{0,BAND_160M,0,1}};
    wmv_update_scope self={123,7,BUS_ADDR};
    reset();
    memcpy(before,ee_bytes,sizeof before);
    control(self,WMV_HOLD_ALL,0);
    control(id,WMV_HOLD_ALL,WMV_HELD); writes=ee_writes;
    control(id,WMV_HOLD_ALL,WMV_HELD);
    assert(ee_writes==writes && passive_hold_active() && finnpa_hold_ready());
    assert(!wmv_hold_permitted(&bus_instance,&tune));
    mains(); bus_parse_message(&tune);
    PINA&=~0x83; PINK&=~6; poll(); check_off();
    control(id,WMV_RESTORE,0);
    PINA=PINK=255; poll();
    control(other,WMV_CANCEL_HOLD,0);
    control(id,WMV_RELEASE_ALL,0); /* restore is mandatory */
    boot(); assert(passive_hold_active()); mains(); check_off();
    control(id,WMV_RESTORE,WMV_REPLAYED);
    control(id,WMV_CANCEL_HOLD,0);
    control(other,WMV_RELEASE_ALL,0);
    PINA&=~0x82; /* A raw key down immediately before release. */
    control(id,WMV_RELEASE_ALL,0); poll(); check_off();
    PINA|=0x80; poll();
    PING&=~0x20; control(id,WMV_RELEASE_ALL,0); PING|=0x20;
    control(id,WMV_RELEASE_ALL,WMV_RELEASED); poll();
    assert(!passive_hold_active() && main_status.mode==MODE_LOCAL);
    check_off();
    boot(); control(id,WMV_RELEASE_ALL,WMV_RELEASED);
    assert(!memcmp(before,ee_bytes,sizeof before));
    control(other,WMV_HOLD_ALL,WMV_HELD);
    control(other,WMV_CANCEL_HOLD,WMV_RELEASED);
    mains(); assert(PORTJ&0x20);
}
static void power_cut(void)
{
    unsigned total;
    volatile unsigned cut;
    reset(); ee_writes=0;
    control(id,WMV_HOLD_ALL,WMV_HELD);
    total=ee_writes; assert(total>2);
    for(cut=1;cut<=total;cut++) {
        reset(); ee_writes=0; ee_cut=cut;
        if(!setjmp(ee_power_cut)) { control(id,WMV_HOLD_ALL,0); assert(0); }
        ee_cut=0; boot();
        mains(); check_off();
        if(cut==total) assert(passive_hold_active());
        else available(0);
    }
    ee_bytes[E2END]^=1; boot(); available(0); mains(); check_off();
    ee_bytes[E2END-15]=0xff; boot(); available(0); mains(); check_off();
}
static void transition(uint8_t cmd)
{
    uint8_t reply=cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED;
    reset();
    control(id,WMV_HOLD_ALL,WMV_HELD);
    if(cmd==WMV_RELEASE_ALL) control(id,WMV_RESTORE,WMV_REPLAYED);
    if(cmd!=WMV_RESTORE) {
        /* RX can become busy between bus_tx_idle and wmv_hold_end. */
        unsigned writes=ee_writes;
        bus_instance.occupied=1;
        control(id,cmd,0);
        assert(ee_writes==writes && passive_hold_active());
        boot(); mains(); check_off(); assert(passive_hold_active());
    }
    ee_drop_write=1;
    control(id,cmd,0);
    ee_drop_write=0;
    assert(bus_instance.hold.session==id.session);
    available(0); mains(); check_off();
    boot(); assert(passive_hold_active());
    /* Reset after writing the stage but before the reply. A matching
     * retry must succeed without erasing any of the preset table. */
    ee_cut=ee_writes+1;
    if(!setjmp(ee_power_cut)) { control(id,cmd,0); assert(0); }
    ee_cut=0; boot();
    assert(passive_hold_active()==(cmd==WMV_RESTORE));
    control(id,cmd,reply);
    if(cmd==WMV_RESTORE) control(id,WMV_RELEASE_ALL,WMV_RELEASED);
    assert(!passive_hold_active()); check_off();
}
int main(void)
{
    idle_checks(); protect(); power_cut();
    transition(WMV_RESTORE); transition(WMV_RELEASE_ALL); transition(WMV_CANCEL_HOLD);
    puts("FinnPA maintenance: off-only admission, PTT, keys, motors, presets, cancellation and reset passed");
    return 0;
}
