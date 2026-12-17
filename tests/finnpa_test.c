#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/main.h"
#include "amplifiers/finnpa/ctrl_board/motor_control.h"
#include "amplifiers/finnpa/ctrl_board/ext_control.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include "wmv_bus/bus_ping.h"
#include <stdio.h>
uint8_t PORTL,PORTD,PORTG,PORTJ,PORTC,PORTE,PINA,PINK,PINE,PING;
static uint16_t adc[2];
static uint8_t tx_full,offline,delayed_fault;
static unsigned remote_presses,remote_releases;
static BUS_MESSAGE sent;
unsigned short a2dConvert10bit(unsigned char channel) { assert(channel<2); return adc[channel]; }
uint8_t bus_allowed_to_send(void) { return !offline; }
uint8_t bus_tx_available(void) { return tx_full ? 0 : BUS_TX_QUEUE_SIZE; }
void bus_check_tx_status(void)
{
    if(delayed_fault) {
        bus_application_faults(delayed_fault);
        delayed_fault=0;
    }
}
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    if(tx_full) return WMV_FULL;
    if(cmd==BUS_CMD_SET_PTT_STATUS) {
        assert(to==1 && length==2 && flags==WMV_ACK_REQUEST);
        if(data[1]) ++remote_presses;
        else ++remote_releases;
    }
    sent.from_addr=from; sent.to_addr=to; sent.flags=flags; sent.cmd=cmd; sent.length=length;
    memcpy(sent.data,data,length); return WMV_OK;
}
void bus_ping_new_stamp(unsigned char address,unsigned char type,unsigned char length,unsigned char *data)
{ (void)address; (void)type; (void)length; (void)data; }
static void poll(uint16_t ms)
{ ee_busy=0; controller_poll(ms,1); }
static void command(uint8_t cmd,uint8_t band,uint8_t segment,uint8_t combination)
{
    BUS_MESSAGE m; memset(&m,0,sizeof m); m.from_addr=1; m.to_addr=BUS_ADDR;
    m.cmd=cmd; m.length=cmd==BUS_CMD_AMPLIFIER_TUNE ? 4 : 1;
    m.data[1]=band; m.data[2]=segment; m.data[3]=combination; bus_parse_message(&m);
}
static void reset(void)
{
    ee_legacy(); PINA=PINK=PINE=PING=255; adc[0]=600; adc[1]=300;
    PORTL=PORTD=PORTG=PORTJ=PORTC=PORTE=0;
    tx_full=offline=delayed_fault=0; remote_presses=remote_releases=0;
    memset(&sent,0,sizeof sent); controller_init();
}
static void power(void) { command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0); assert(main_status.amp_flags==1); }
static void operate(void) { command(BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,0,0,0); }
static void ready(void)
{
    reset(); power();
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3);
    poll(3); poll(2); operate();
    assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
}
static void debounce(void) { poll(5); poll(5); }
static void check_feedback_faults(void)
{
    unsigned i;
    ready();
    adc[0]=500; command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3);
    poll(2); adc[1]=0; poll(2);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTL&0xfcu) && !(PORTD&0x30u));
    adc[1]=700; adc[0]=600; poll(5);
    PING&=~(1u<<5); poll(30);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTJ&9u));

    /* A bad sample on the keying edge must not even pulse the TX/RX relay. */
    ready(); adc[1]=0; PING&=~(1u<<5); poll(1);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTJ&9u));
    adc[1]=300; poll(30);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTJ&9u));
    PING|=1u<<5; poll(1);
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3); debounce();
    assert(main_status.amp_op_status==AMP_OP_STATUS_READY);

    /* Crossing a target for one sample cannot establish READY. */
    ready(); adc[1]=200; command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3);
    adc[1]=500; poll(6); adc[1]=200;
    for(i=0;i<10;++i) {
        poll(2);
        assert(main_status.amp_op_status!=AMP_OP_STATUS_READY);
    }
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR);

    /* The other capacitor may drift while its partner is moving. */
    ready(); adc[0]=500; command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3);
    adc[1]=350; adc[0]=600; poll(6);
    assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    adc[1]=300+MOTOR_TARGET_TOLERANCE; poll(2);
    controller_poll(5,0);
    assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    poll(2); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);

    poll(OPERATE_MAINS_LIMIT);
    command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0);
    assert(main_status.amp_op_status==AMP_OP_STATUS_OFF);
    adc[1]=500; poll(OPERATE_MAINS_LIMIT); power(); operate();
    assert(main_status.amp_op_status!=AMP_OP_STATUS_READY);
}
static void check_local_controls(void)
{
    uint8_t i;
    uint16_t tune,load;
    reset(); power();
    PINA&=~(1u<<1); PINK&=~(1u<<3); debounce();
    adc[1]=201; adc[0]=501;
    PINA&=~(1u<<7); debounce();
    PINK&=~(1u<<1); debounce();
    assert(presets_get(0,1,0,&tune,&load) && tune==301 && load==601 && !presets_busy());
    PINK|=1u<<1; debounce();
    PINK&=~((1u<<1)|(1u<<2)); debounce();
    PINA|=1u<<7; debounce(); /* Releasing a previous jog cannot cancel recall. */
    assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    PINK|=1u<<1; debounce(); adc[1]=250; adc[0]=550;
    PINK&=~(1u<<1); debounce();
    assert(presets_get(0,1,0,&tune,&load) && tune==301 && load==601 && !presets_busy());
    adc[1]=301; adc[0]=601; debounce();
    assert(main_status.amp_op_status==AMP_OP_STATUS_STDBY);
    for(i=0;i<2;++i) {
        adc[1-i]=102;
        motor_control_jog(i,MOTOR_DIR_CW,10);
        assert(motor_control_result(i)==MOTOR_IDLE);
        motor_control_jog(i,MOTOR_DIR_CCW,11);
        assert(motor_control_result(i)==MOTOR_MOVING);
        adc[1-i]=948;
        motor_control_jog(i,MOTOR_DIR_CCW,12);
        assert(motor_control_result(i)==MOTOR_IDLE);
        motor_control_jog(i,MOTOR_DIR_CW,13);
        assert(motor_control_result(i)==MOTOR_MOVING);
        motor_control_stepper_off(i);
    }
}
static void check_ptt_feedback(void)
{
    /* A PTT edge can arrive between Timer1 events. No pulse on bad feedback. */
    ready(); adc[1]=0; PING&=~(1u<<5);
    controller_poll(0,0);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTJ&9u) && !(PORTE&64u));
    adc[1]=300; poll(30); assert(!(PORTJ&9u));

    /* A fault during TX removes grid, but must not switch the TX/RX relay
     * until PG5 is released. Even one bad sample latches the fault. */
    ready(); PING&=~(1u<<5); controller_poll(0,0); poll(INTERVAL_PRE_TIME_GRID);
    assert((PORTJ&9u)==9u);
    adc[0]=0; poll(1);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && (PORTJ&9u)==1u);
    adc[0]=600; poll(500); assert((PORTJ&9u)==1u && ext_control_switching_blocked());
    PING|=1u<<5; poll(1); poll(INTERVAL_POST_TIME_TXRX-1);
    assert((PORTJ&9u)==1u && ext_control_switching_blocked());
    poll(1); assert(!(PORTJ&9u) && !ext_control_switching_blocked());
}
static void check_retarget_stall(void)
{
    unsigned alternate;
    for(alternate=0;alternate<2;++alternate) {
        ready(); adc[1]=200;
        if(alternate) assert(presets_save(0,0,4,150,600));
        command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3);
        poll(4000);
        command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,alternate ? 4 : 3);
        poll(MOTOR_STALL_MS-4001);
        assert(motor_control_result(0)==MOTOR_MOVING);
        poll(1);
        assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTL&0xfcu) && !(PORTD&0x30u));
        adc[1]=300; command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3); debounce();
        assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
    }
}
static void check_save_selection(void)
{
    uint16_t tune,load;
    unsigned limit=64;
    ready(); poll(OPERATE_MAINS_LIMIT);
    command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0);
    PINA&=~(1u<<1); PINK&=~(1u<<3); debounce();
    PINK&=~(1u<<1); debounce();
    assert(!presets_busy() && presets_get(0,1,3,&tune,&load) && tune==301 && load==601);
    adc[1]=490; adc[0]=420; poll(OPERATE_MAINS_LIMIT);
    power(); operate(); PING&=~(1u<<5); poll(1); poll(20);
    assert(main_status.amp_op_status!=AMP_OP_STATUS_READY && !(PORTJ&9u));

    /* In-range manual tuning under RF remains intentional. Store those
     * positions, including when they differ greatly from the last recall. */
    ready(); adc[1]=700; poll(2000); PING&=~(1u<<5); poll(1); poll(20);
    assert(main_status.amp_op_status==AMP_OP_STATUS_READY && (PORTJ&9u)==9u);
    PINA&=~(1u<<1); PINK&=~(1u<<3); debounce();
    PINA&=~(1u<<7); debounce(); adc[1]=720; PINA|=1u<<7; debounce();
    PINK&=~(1u<<1); debounce();
    assert((PORTJ&9u)==9u && presets_get(0,1,3,&tune,&load) && tune==720 && load==600);

    /* An empty A2 is a valid selection for establishing a preset. After
     * switching to Local, Save must not touch the previous A1 position. */
    reset(); power(); adc[1]=301; adc[0]=601;
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,1,1); debounce();
    assert(presets_save(0,1,2,0xffff,0xffff));
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,1,2);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && main_status.curr_ant_comb==2);
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,1,16); /* Malformed selection. */
    PINA&=~(1u<<1); PINK&=~(1u<<3); debounce();
    adc[1]=450; adc[0]=650; PINK&=~(1u<<1); debounce();
    while(presets_busy()) { assert(--limit); poll(1); }
    controller_init();
    assert(presets_get(0,1,1,&tune,&load) && tune==301 && load==601);
    assert(presets_get(0,1,2,&tune,&load) && tune==450 && load==650);

    /* No previous preset exists on a fresh board. A remote selection must
     * still carry its antenna mask through Local Recall, adjustment and Save. */
    reset(); ee_reset(); controller_init(); power();
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,1,4);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !ext_control_get_active_band());
    PINA&=~(1u<<1); PINK&=~(1u<<3); debounce();
    PINK&=~(1u<<2); debounce(); PINK|=1u<<2; debounce();
    assert(ext_control_get_active_band()==BAND_160M);
    adc[1]=420; adc[0]=620; PINK&=~(1u<<1); debounce();
    assert(presets_get(0,1,4,&tune,&load) && tune==420 && load==620);
    assert(presets_get(0,1,0,&tune,&load) && tune==0xffff && load==0xffff);
    operate(); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);

    /* An unreadable committed journal must surface as an amplifier fault. */
    reset(); ee_bytes[PRESET_JOURNAL_ADDRESS+8u]=0xa7;
    controller_init(); power(); operate();
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3); debounce();
    assert(presets_faulted() && main_status.amp_op_status==AMP_OP_STATUS_ERROR);
    PING&=~(1u<<5); poll(1); poll(20); assert(!(PORTJ&9u));
}
static void check_remote_release(void)
{
    reset(); power(); PINA&=~1u; debounce();
    assert(remote_presses==1);
    PINA|=1u; debounce(); assert(remote_releases==1);
    delayed_fault=WMV_FAULT_DELIVERY; poll(1);
    poll(BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1); assert(remote_releases==1);
    poll(1); assert(remote_releases==2);
    poll(1); poll(5000); assert(remote_releases==2 && remote_presses==1);
    PINA&=~1u; debounce(); assert(remote_presses==2);
    offline=1; bus_application_faults(WMV_FAULT_SYNC); poll(5000);
    offline=0; poll(1); assert(remote_releases==3);
    poll(5000); assert(remote_presses==2);
    PINA|=1u; debounce(); PINA&=~1u; debounce(); assert(remote_presses==3);
}
int main(void)
{
    unsigned i; uint16_t tune,load;
    reset(); assert(main_status.amp_op_status==AMP_OP_STATUS_OFF); power();
    assert(main_status.amp_op_status==AMP_OP_STATUS_STDBY);
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,3); assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    poll(4); assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    poll(1); assert(main_status.amp_op_status==AMP_OP_STATUS_STDBY);
    command(BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,0,0,0); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
    /* Both motors, including LOAD, must arrive. Exact target is completion. */
    adc[0]=550; command(BUS_CMD_AMPLIFIER_TUNE,BAND_160M,0,4); poll(5);
    assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING && motor_control_result(1)==MOTOR_MOVING);
    adc[0]=600; poll(2); assert(main_status.amp_op_status==AMP_OP_STATUS_TUNING);
    poll(2); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
    /* Unknown bands, short frames, foreign subaddresses and bad indices never
     * index the tables or switch the relays. */
    for(i=0;i<256;++i) if(main_get_band_index(i)==FINNPA_INVALID_BAND && i!=99) {
        command(BUS_CMD_AMPLIFIER_TUNE,i,0,1); assert(main_status.curr_band==BAND_160M);
    }
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,3,1); command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,0,16);
    assert(main_status.curr_band==BAND_160M);
    { BUS_MESSAGE m; memset(&m,0,sizeof m); m.from_addr=1; m.to_addr=BUS_ADDR; m.cmd=BUS_CMD_AMPLIFIER_TUNE;
      for(i=0;i<4;++i) { m.length=i; bus_parse_message(&m); }
      m.length=4; m.data[0]=1; m.data[1]=BAND_80M; bus_parse_message(&m); }
    assert(main_status.curr_band==BAND_160M);
    /* Raw TX and the entire release tail forbid band/HV/mains switching. */
    PING&=~(1u<<5); command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,0,1); assert(main_status.curr_band==BAND_160M);
    poll(1); assert((PORTJ&1u) && !(PORTJ&8u)); poll(19); assert(!(PORTJ&8u)); poll(1); assert(PORTJ&8u);
    PING|=1u<<5; poll(1); assert(!(PORTJ&8u) && (PORTJ&1u));
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,0,1); assert(main_status.curr_band==BAND_160M);
    /* Re-key cancels the old release. No stale event may open TX/RX. */
    PING&=~(1u<<5); poll(5); poll(10); assert((PORTJ&1u) && !(PORTJ&8u)); poll(10); assert(PORTJ&8u);
    PING|=1u<<5; poll(1); poll(10); assert(!(PORTJ&9u));
    /* A stalled or out-of-range pot fails, instead of running forever/ready. */
    adc[0]=550; command(BUS_CMD_AMPLIFIER_TUNE,99,99,4); poll(1); poll(MOTOR_STALL_MS);
    assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && !(PORTL&0xfcu));
    adc[0]=600; command(BUS_CMD_AMPLIFIER_TUNE,99,99,4); debounce(); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
    adc[1]=0; poll(1); assert(main_status.amp_op_status==AMP_OP_STATUS_ERROR && (PORTG&4u));
    /* Motor timing and the relay sequence also work across 16-bit rollover. */
    adc[1]=300; motor_control_init(); adc[1]=250; motor_control_process(65530);
    assert(motor_control_goto(0,300,65530)); motor_control_process(5); assert(motor_control_result(0)==MOTOR_MOVING);
    motor_control_process(5000); assert(motor_control_result(0)==MOTOR_FAULT);
    reset(); power();
    /* Local middle segment is initialized from both contacts, not an edge. */
    PINA&=~(1u<<1); PINK&=~(1u<<3); poll(5); poll(5); assert(main_status.mode==MODE_LOCAL);
    adc[1]=450; adc[0]=650; poll(1);
    PINK&=~(1u<<1); poll(5); poll(5); /* Save local MID, combination zero. */
    assert(presets_get(0,1,0,&tune,&load) && tune==450 && load==650);
    assert(presets_get(0,0,0,&tune,&load) && tune==300 && load==600);
    PINK|=1u<<1; poll(5); poll(5);
    PINA&=~(1u<<7); poll(5); poll(5); assert(motor_control_result(0)==MOTOR_MOVING);
    PINA|=1u<<1; poll(5); poll(5); assert(main_status.mode==MODE_REMOTE && motor_control_result(0)==MOTOR_IDLE);
    PINA|=1u<<7; poll(5); poll(5); assert(motor_control_result(0)==MOTOR_IDLE);
    /* No parent means no broadcast radio-PTT command. Backpressure retries a
     * release, and retained status does not disappear when the queue is full. */
    reset(); PINA&=~1u; poll(5); poll(5); assert(sent.cmd!=BUS_CMD_SET_PTT_STATUS);
    PINA|=1u; poll(5); poll(5); power();
    PINA&=~1u; poll(5); poll(5); assert(sent.cmd==BUS_CMD_SET_PTT_STATUS && sent.to_addr==1 && sent.data[1]==1);
    tx_full=1; PINA|=1u; poll(5); poll(5); assert(sent.data[1]==1);
    tx_full=0; poll(1); assert(sent.cmd==BUS_CMD_SET_PTT_STATUS && sent.to_addr==1 && sent.data[1]==0);
    check_feedback_faults(); check_local_controls(); check_remote_release();
    check_ptt_feedback(); check_retarget_stall(); check_save_selection();
#ifdef WMV_UPDATE_PROTOTYPE
    ready(); finnpa_hold_begin();
    PINA&=~(1u<<1); debounce();
    assert(finnpa_hold_end() && main_status.mode==MODE_LOCAL);
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,1,1);
    assert(main_status.curr_band==BAND_160M);
    finnpa_hold_begin(); PINA|=1u<<1; debounce();
    assert(finnpa_hold_end() && main_status.mode==MODE_REMOTE);
    command(BUS_CMD_AMPLIFIER_TUNE,BAND_80M,1,1);
    assert(main_status.curr_band==BAND_80M);
    reset(); power();
    PINA&=~(1u<<1); poll(5); poll(5);
    PINA&=~(1u<<7); poll(5); poll(5); assert(motor_control_result(0)==MOTOR_MOVING);
    finnpa_hold_begin(); poll(10); assert(motor_control_result(0)==MOTOR_IDLE);
    poll(10000); command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0);
    assert(main_status.amp_flags&(1u<<AMP_STATUS_MAINS));
    PINA|=1u<<7; poll(5); poll(5);
    PINA&=~(1u<<7); poll(5); poll(5);
    assert(finnpa_hold_end()); poll(5); poll(5);
    assert(motor_control_result(0)==MOTOR_IDLE);
    reset(); power(); PINA&=~1u; poll(5); poll(5); assert(remote_presses==1);
    finnpa_hold_begin(); poll(5); assert(remote_releases==1); poll(5);
    assert(finnpa_hold_end()); poll(10); assert(remote_presses==1);
#endif
    puts("FinnPA controller: presets, both motors, input validation, local controls and PTT sequencing passed"); return 0;
}
