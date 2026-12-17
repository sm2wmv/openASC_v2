#include "driver_unit_v2/main.h"
#include "wmv_bus/bus_commands.h"
#include <avr/io.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint8_t PORTA,PORTB,PORTC,PORTD,PORTF,PORTG;
static uint32_t pins(void)
{
    return ((uint32_t)(PORTB>>4)) | ((uint32_t)((PORTG>>3)&3u)<<4) |
        ((uint32_t)(PORTD>>4)<<6) | ((uint32_t)PORTC<<10) |
        ((uint32_t)((PORTG>>2)&1u)<<18) | ((uint32_t)(PORTA>>7)<<19);
}
static uint32_t bit(uint8_t output) { return UINT32_C(1)<<(output-1u); }
static void check(uint32_t expected)
{
    assert(driver_status.driver_output_state==expected && pins()==expected);
    assert((PORTB&15u)==15 && (PORTD&15u)==15 && (PORTA&127u)==127 && (PORTG&0xe3u)==0xe3);
}
static void reset(void)
{
    PORTA=PORTB=PORTC=PORTD=PORTG=255; PORTF=128;
    driver_control_init(); ptt_polarity=0; check(0);
}
static void command(uint8_t owner,uint8_t cmd,uint8_t n,const uint8_t *data)
{
    BUS_MESSAGE m={0}; m.from_addr=owner; m.cmd=cmd; m.length=n;
    if(n) memcpy(m.data,data,n);
    assert(driver_message_ready(&m)); bus_parse_message(&m);
}
static void mapping(uint8_t owner,uint8_t input)
{ uint8_t data[]={DEVICE_ID_MAINBOX,input,1,1,0}; command(owner,BUS_CMD_PING,5,data); }
int main(void)
{
    unsigned i,j;
    const uint8_t set[]={0x16,0x18,0x1a,0x1e,0x26,0x29,0x2c,0x2f};
    const uint8_t clear[]={0x22,0x23,0x24,0x1d,0x28,0x2b,0x2e,0x31};
    BUS_MESSAGE m={0};
    driver_status_struct before;
    for(i=1;i<=20;++i) {
        uint8_t output=i;
        reset(); command(2,0x16,1,&output); check(bit(output));
        command(3,0x17,1,&output); check(bit(output));
        command(2,0x17,1,&output); check(0);
    }
    for(j=0;j<sizeof set;++j) for(i=0;i<256;++i) {
        uint8_t data[]={1,(uint8_t)i};
        reset(); command(2,set[j],2,data);
        check(i>=1 && i<=20 ? bit(1)|bit(i) : 0); /* Whole malformed command rejected. */
    }
    for(j=0;j<sizeof set;++j) {
        reset(); command(2,set[j],2,(uint8_t[]){1,20}); command(3,set[j],2,(uint8_t[]){2,19});
        command(2,clear[j],0,0); check(bit(2)|bit(19));
    }
    reset(); mapping(2,1); mapping(3,2);
    command(2,0x12,3,(uint8_t[]){1,17,20}); command(2,0x14,2,(uint8_t[]){2,17});
    command(3,0x12,2,(uint8_t[]){3,18}); command(3,0x14,2,(uint8_t[]){4,18});
    command(2,0x10,0,0); command(3,0x10,0,0); check(bit(2)|bit(17)|bit(4)|bit(18));
    driver_poll_ptt((1u<<6)|(1u<<4)); /* Both PTT inputs change in one sample. */
    check(bit(1)|bit(17)|bit(20)|bit(3)|bit(18)); assert(ptt_status_current==3 && PORTF==131);
    command(2,0x1a,1,(uint8_t[]){5});
    check(bit(1)|bit(17)|bit(20)|bit(3)|bit(18)|bit(5));
    command(2,0x24,0,NULL); check(bit(1)|bit(17)|bit(20)|bit(3)|bit(18));
    command(2,0x1e,1,(uint8_t[]){6}); command(2,0x1c,1,(uint8_t[]){6});
    check(bit(1)|bit(17)|bit(20)|bit(3)|bit(18));
    m=(BUS_MESSAGE){2,1,0,1,0x1a,1,{1}};
    assert(!driver_message_ready(&m)); /* RX request cannot steal a live TX contact. */
    m=(BUS_MESSAGE){2,1,0,1,0x1b,1,{17}};
    assert(!driver_message_ready(&m)); /* Nor open a shared TX/RX combination contact. */
    m=(BUS_MESSAGE){2,1,0,1,0x16,1,{5}};
    assert(!driver_message_ready(&m)); bus_parse_message(&m); check(bit(1)|bit(17)|bit(20)|bit(3)|bit(18));
    m=(BUS_MESSAGE){4,1,0,1,BUS_CMD_SET_PTT_SETTINGS,2,{3,6}};
    assert(!driver_message_ready(&m)); /* Mapping another active radio is also deferred. */
    driver_poll_ptt(0); check(bit(2)|bit(17)|bit(4)|bit(18));
    command(4,0x15,1,(uint8_t[]){4}); check(bit(2)|bit(17)|bit(4)|bit(18));
    command(2,0x11,0,0); check(bit(4)|bit(18));
    assert(driver_status.driver_output_state_tx_comb==(bit(3)|bit(18)));
    assert(driver_status.driver_output_state_rx_comb==(bit(4)|bit(18)));
    driver_poll_ptt(1u<<4); check(bit(3)|bit(18));
    mapping(3,2); /* An ordinary status refresh is allowed during TX. */
    m=(BUS_MESSAGE){3,1,0,0,BUS_CMD_PING,5,{DEVICE_ID_MAINBOX,7,1,1,0}};
    assert(!driver_message_ready(&m)); driver_poll_ptt(0); assert(driver_message_ready(&m)); bus_parse_message(&m);
    assert(get_ptt_interlock_input(3)==7 && !driver_status.ptt_interlock_input[1]);
    driver_poll_ptt(1u<<1); check(bit(3)|bit(18)); driver_poll_ptt(0); check(bit(4)|bit(18));
    ptt_polarity=1; driver_poll_ptt(127); assert(!ptt_status_current && PORTF==128);
    driver_poll_ptt(127u^(1u<<1)); check(bit(3)|bit(18)); driver_poll_ptt(127);
    before=driver_status;
    for(i=8;i<256;++i) { m.data[1]=i; bus_parse_message(&m); assert(!memcmp(&before,&driver_status,sizeof before)); }
    for(i=0;i<2;++i) { m.length=i; bus_parse_message(&m); assert(!memcmp(&before,&driver_status,sizeof before)); }
    command(3,BUS_CMD_SHUTTING_DOWN,0,0); check(0); assert(!get_ptt_interlock_input(3));
    puts("Driver unit: all 20 GPIO outputs, whole-packet bounds, owner isolation, simultaneous PTT, polarity, mapping and deferred mutations passed");
    return 0;
}
