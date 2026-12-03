#include "front_panel/computer_interface.h"
#include "front_panel/usart.h"
#include "front_panel/configuration.h"
#include "front_panel/version.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t input[1024],output[1024],lost,idle,space=63;
static unsigned in_head,in_tail,out_count,applied,resets,init_resets,clock_sets;
static uint32_t now;
uint32_t event_queue_time(void) { return now++; }
uint8_t usart_receive(uint8_t *b)
{ if(lost) { lost=0; in_tail=in_head; return 2; } if(in_tail==in_head) return 0; *b=input[in_tail++]; return 1; }
uint8_t usart1_write(const uint8_t *b,uint8_t n)
{ assert(n<=space); memcpy(output+out_count,b,n); out_count+=n; return 1; }
uint8_t usart1_tx_idle(void) { return idle; }
uint8_t usart1_tx_free(void) { return space; }
void usart_set_cat_mode(uint8_t enabled,uint8_t model) { assert(!enabled && !model); }
void configuration_reset(void) { ++init_resets; }
uint8_t configuration_apply(uint8_t cmd,uint8_t n,const uint8_t *b)
{ assert(cmd==0x15 && n==50 && b[0]==2 && b[49]==49); ++applied; return 1; }
unsigned char ds1307_set_time(char *p) { ++clock_sets; return p[0]==0; }
void forceHardReset(void) { ++resets; }
static void frame(uint8_t cmd,uint8_t n)
{
    unsigned i; input[in_head++]=0xfe; input[in_head++]=0xfe; input[in_head++]=cmd; input[in_head++]=n;
    for(i=0;i<n;++i) input[in_head++]=(uint8_t)i;
    if(cmd==0x15 && n) input[in_head-n]=2;
    input[in_head++]=0xfd;
}
static void reply(uint8_t cmd)
{ assert(out_count==5 && !memcmp(output,(uint8_t[]){0xfe,0xfe,cmd,0,0xfd},5)); out_count=0; }
int main(void)
{
    computer_interface_activate_setup(); computer_interface_init(); assert(computer_interface_is_active());
    frame(0x15,50); frame(4,0);
    space=19; computer_interface_parse_data(); assert(!applied && !in_tail);
    space=63; computer_interface_parse_data(); assert(applied==1 && in_tail==55); reply(0xfa);
    computer_interface_parse_data(); reply(4);
    frame(3,0); computer_interface_parse_data(); assert(output[2]==3 && output[3]==strlen(VERSION));
    assert(!memcmp(output+4,VERSION,strlen(VERSION))); out_count=0;
    frame(0x10,6); computer_interface_parse_data(); reply(0xfb); assert(!clock_sets);
    frame(0x10,7); computer_interface_parse_data(); reply(0xfa); assert(clock_sets==1);
    frame(0x15,255); for(unsigned i=0;i<5;++i) computer_interface_parse_data(); reply(0xfb); assert(applied==1);
    frame(0x15,50); lost=1; computer_interface_parse_data(); reply(0xfb); assert(applied==1 && init_resets>=3);
    /* ISP builds reject the old bootloader request and keep accepting setup. */
    frame(1,0); computer_interface_parse_data(); reply(0xfb);
    idle=1; computer_interface_send_data(); assert(!resets && computer_interface_is_active());
    frame(1,1); computer_interface_parse_data(); reply(0xfb);
    frame(4,0); computer_interface_parse_data(); reply(4);
    frame(2,0); idle=0; computer_interface_parse_data(); reply(0xfa);
    computer_interface_send_data(); assert(!resets);
    frame(4,0); computer_interface_parse_data(); assert(!out_count);
    idle=1; computer_interface_send_data(); assert(resets==1);
    computer_interface_parse_data(); reply(4);
    computer_interface_deactivate_setup(); frame(4,0); computer_interface_parse_data(); assert(!out_count);
    puts("Setup integration: deferred ACK/write, backpressure, FIFO commands, overflow reset, unsupported bootloader rejection and reset after physical ACK completion passed");
    return 0;
}
