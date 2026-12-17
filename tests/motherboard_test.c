#include "motherboard/controller.h"
#include "motherboard/keyboard.h"
#include "millisecond_clock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"motherboard line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
int main(void)
{
    mb_controller c;
    mb_power_button button={0};
    unsigned value,i;
    uint8_t fraction=MILLISECOND_CLOCK_INITIAL_FRACTION, compare=MILLISECOND_CLOCK_INITIAL_COMPARE;
    uint32_t cycles=0;
    for(i=0;i<1000;++i) { cycles+=compare+1u; compare=millisecond_clock_next(&fraction); }
    CHECK(cycles==230400);
    for (value=0;value<256;++value) {
        uint8_t data=(uint8_t)value;
        mb_init(&c);
        CHECK(mb_command(&c,0x16,1,&data)==(value>=1 && value<=12 ? MB_APPLIED:MB_INVALID));
        CHECK(c.outputs==(value>=1 && value<=12 ? (1U<<(value-1)):0));
    }
    mb_init(&c);
    CHECK(mb_command(&c,0x16,2,(uint8_t[]){1,13})==MB_INVALID && !c.outputs);
    CHECK(mb_command(&c,0x16,2,(uint8_t[]){1,9})==MB_APPLIED);
    CHECK(mb_command(&c,0x18,2,(uint8_t[]){2,12})==MB_APPLIED);
    CHECK(mb_port_a(&c)==0x90);
    CHECK(mb_command(&c,0x22,0,NULL)==MB_APPLIED && c.outputs==((1U<<1)|(1U<<11)));
    CHECK(mb_command(&c,0x21,0,NULL)==MB_APPLIED && !c.outputs);
    CHECK(mb_command(&c,0xc2,1,(uint8_t[]){0})==MB_INVALID);
    CHECK(mb_command(&c,0xc2,2,(uint8_t[]){5,1})==MB_INVALID);
    CHECK(mb_command(&c,0xc2,2,(uint8_t[]){2,1})==MB_APPLIED && c.aux==4);
    CHECK(mb_bcd(4)==1 && mb_bcd(8)==2 && mb_bcd(1)==4 && mb_bcd(2)==8);
    CHECK(mb_command(&c,0xc1,1,(uint8_t[]){0})==MB_INVALID && c.power);
    CHECK(mb_command(&c,0xc1,0,NULL)==MB_APPLIED && !c.power);
    for(i=0;i<5000;++i) mb_power_tick(&button,0,1);
    for(i=0;i<25;++i) mb_power_tick(&button,1,1);
    for(i=0;i<25;++i) mb_power_tick(&button,0,1);
    CHECK(!button.pending);
    for(i=0;i<1000;++i) mb_power_tick(&button,0,1);
    CHECK(button.pending);
    /* A delayed foreground poll must complete a stable press/release, even
     * when elapsed plus an existing debounce count exceeds AVR UINT_MAX. */
    for(i=0;i<20;++i) {
        memset(&button,0,sizeof button);
        mb_power_tick(&button,0,UINT16_MAX);
        mb_power_tick(&button,1,1); mb_power_tick(&button,1,(uint16_t)i);
        mb_power_tick(&button,1,UINT16_MAX);
        CHECK(button.stable && button.pressed && !button.pending);
        mb_power_tick(&button,0,1); mb_power_tick(&button,0,(uint16_t)i);
        mb_power_tick(&button,0,UINT16_MAX);
        CHECK(!button.stable && !button.pressed && button.pending && !button.waiting);
    }
    /* Holding the power button during startup is not a new shutdown press. */
    memset(&button,0,sizeof button); mb_power_tick(&button,1,UINT16_MAX);
    mb_power_tick(&button,0,1); mb_power_tick(&button,0,UINT16_MAX);
    CHECK(!button.pending);
    for(value=0;value<256;++value) {
        ps2_decoder decoder={0}; uint8_t out=0,parity=1;
        CHECK(!ps2_receive_bit(&decoder,0,&out));
        for(i=0;i<8;++i) { uint8_t bit=(uint8_t)((value>>i)&1); parity^=bit; CHECK(!ps2_receive_bit(&decoder,bit,&out)); }
        CHECK(!ps2_receive_bit(&decoder,parity,&out)); CHECK(ps2_receive_bit(&decoder,1,&out) && out==value);
        CHECK(!ps2_receive_bit(&decoder,0,&out));
        for(i=0;i<8;++i) ps2_receive_bit(&decoder,(uint8_t)((value>>i)&1),&out);
        ps2_receive_bit(&decoder,!parity,&out); CHECK(!ps2_receive_bit(&decoder,1,&out));
    }
    puts("Motherboard: relay bounds/atomic commands, groups, AUX/BCD/power and PS/2 parity passed");
    return 0;
}
