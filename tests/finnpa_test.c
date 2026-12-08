#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/main.h"
#include "amplifiers/finnpa/ctrl_board/motor_control.h"
#include "amplifiers/finnpa/ctrl_board/ext_control.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include "wmv_bus/bus_ping.h"
#include <stdio.h>
uint8_t PORTL,PORTD,PORTG,PORTJ,PORTC,PORTE,PINA,PINK,PINE,PING;
static uint16_t adc[2];
static uint8_t tx_full;
static BUS_MESSAGE sent;
unsigned short a2dConvert10bit(unsigned char channel) { assert(channel<2); return adc[channel]; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_available(void) { return !tx_full; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    if(tx_full) return WMV_FULL;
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
    PORTL=PORTD=PORTG=PORTJ=PORTC=PORTE=0; tx_full=0; memset(&sent,0,sizeof sent); controller_init();
}
static void power(void) { command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0); assert(main_status.amp_flags==1); }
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
    adc[0]=600; poll(2); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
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
    adc[0]=600; command(BUS_CMD_AMPLIFIER_TUNE,99,99,4); poll(5); assert(main_status.amp_op_status==AMP_OP_STATUS_READY);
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
    puts("FinnPA controller: presets, both motors, input validation, local controls and PTT sequencing passed"); return 0;
}
