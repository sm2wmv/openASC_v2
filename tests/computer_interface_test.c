#include "front_panel/computer_interface.h"
#include "front_panel/usart.h"
#include "front_panel/configuration.h"
#include "front_panel/version.h"
#include "config_readback.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t input[1024],output[1024],lost,idle,space=63;
static unsigned in_head,in_tail,out_count,applied,resets,init_resets,clock_sets;
static uint32_t now;
#ifdef OPENASC_UPDATES
#include "bootloader/wake.h"
static uint8_t held,transmitting,installed,requested,handoff[FW_REQUEST];
unsigned char sequencer_inputs_held(void) { return held; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
uint8_t main_boot_installed(void) { return installed; }
void main_boot_handoff(const uint8_t *hello) { memcpy(handoff,hello,FW_REQUEST); }
void setup_request(void) { ++requested; }
#endif
#ifdef OPENASC_GATEWAY
#include "front_panel/gateway_port.h"
#include "front_panel/bus_scan.h"
static uint8_t locked,record;
uint8_t gateway_locked(void) { return locked; }
uint8_t gateway_record_pending(void) { return record; }
void gateway_usb(const uint8_t *p,uint8_t n,uint8_t out[GW_REPLY])
{ (void)p; (void)n; memset(out,0,GW_REPLY); }
void scan_request(const uint8_t *p,uint8_t n,uint8_t *out,uint32_t t,uint8_t lock)
{ (void)p; (void)n; (void)t; (void)lock; memset(out,0,SCAN_REPLY); }
#endif
static uint8_t healthy=1,chunk_ok=1;
unsigned char eeprom_is_healthy(void) { return healthy; }
unsigned char eeprom_read_config_chunk(unsigned char kind,unsigned char index,unsigned int offset,unsigned char count,unsigned char *data)
{
    unsigned i;
    if(!chunk_ok || kind!=CONFIG_RECORD_RX || index || offset!=255 || count!=32) return 0;
    for(i=0;i<count;++i) data[i]=(uint8_t)(offset+i);
    return 1;
}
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
    space=CONFIG_READ_FRAME_MAX-1; computer_interface_parse_data(); assert(!applied && !in_tail);
    space=63; computer_interface_parse_data(); assert(applied==1 && in_tail==55); reply(0xfa);
    computer_interface_parse_data(); reply(4);
    frame(3,0); computer_interface_parse_data(); assert(output[2]==3 && output[3]==strlen(VERSION));
    assert(!memcmp(output+4,VERSION,strlen(VERSION))); out_count=0;
    frame(CONFIG_READ_INFO,0); computer_interface_parse_data();
    assert(output[2]==CONFIG_READ_INFO && output[3]==8+2*CONFIG_RECORD_COUNT && output[4]==CONFIG_READ_VERSION && output[5]==32);
    assert(output[20]==0 && output[21]==125); /* Packed v12 band record, six segments. */
    assert(output[9]==CONFIG_RECORD_COUNT && output[26]==0 && output[27]==8 && output[28]==0 && output[29]==6);
    assert(output[30]==0 && output[31]==CONFIG_METER_SCALE_RECORD_SIZE);
    assert(output[32]==0 && output[33]==6);
    assert(config_read_crc(output+4,6+2*CONFIG_RECORD_COUNT)==((unsigned)output[10+2*CONFIG_RECORD_COUNT]<<8|output[11+2*CONFIG_RECORD_COUNT])); out_count=0;
    healthy=0; frame(CONFIG_READ_INFO,0); computer_interface_parse_data();
    assert(output[2]==CONFIG_READ_INFO && output[4]==CONFIG_READ_VERSION);
    out_count=0; healthy=1; /* A blank/old layout can still advertise capabilities. */
    frame(CONFIG_READ_RECORD,5);
    memcpy(input+in_head-6,(uint8_t[]){CONFIG_RECORD_RX,0,0,255,32},5);
    computer_interface_parse_data();
    assert(out_count==CONFIG_READ_FRAME_MAX && output[3]==39 && output[9]==255 && output[10]==0);
    assert(config_read_crc(output+4,37)==((unsigned)output[41]<<8|output[42])); out_count=0;
    chunk_ok=0; frame(CONFIG_READ_RECORD,5); computer_interface_parse_data(); reply(0xfb);
    frame(CONFIG_READ_RECORD,4); computer_interface_parse_data(); reply(0xfb);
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
    computer_interface_parse_data(); computer_interface_send_data(); assert(!out_count && resets==1);
    computer_interface_deactivate_setup(); frame(4,0); computer_interface_parse_data(); assert(!out_count);
#ifdef OPENASC_UPDATES
    {
        uint8_t hello[FW_REQUEST]={'O','A','S','C',FW_VERSION,FW_MOTHERBOARD,FW_HELLO};
        unsigned i;
        fw_put(hello+7,0x12345678UL); fw_put(hello+11,fw_crc(hello,11));
        in_tail=in_head=0; computer_interface_init();
        /* Ordinary DTR transitions cannot enter setup. A complete pulse
         * train can, but acknowledge only after live setup is active. */
        now=0xfffff000u;
        computer_interface_poll_dtr(0);
        for(i=0;i<20;i++) { now+=249; computer_interface_poll_dtr(!(i&1)); }
        assert(!requested && !out_count);
        now=0xffffff00u;
        computer_interface_poll_dtr(1);
        for(i=0;i<FW_WAKE_INTERVALS;i++) {
            now+=fw_wake_ms(i)-1; computer_interface_poll_dtr(i&1);
        }
        assert(requested==1 && !out_count);
        computer_interface_activate_setup(); computer_interface_init(); computer_interface_send_data();
        assert(out_count==10 && output[2]==FW_WAKE_COMMAND && !memcmp(output+4,FW_WAKE_DATA,5));
        out_count=0; requested=0;
#ifdef OPENASC_GATEWAY
        /* Live hold, then offline cold setup with only the EEPROM record.
         * Neither the panel nor motherboard can be selected in either case. */
        installed=1;
        for(i=0;i<4;i++) {
            locked=i<2; record=!locked;
            hello[5]=(i&1) ? FW_MOTHERBOARD : FW_FRONT;
            fw_put(hello+11,fw_crc(hello,11));
            frame(FW_COMMAND,FW_REQUEST);
            memcpy(input+in_head-FW_REQUEST-1,hello,FW_REQUEST);
            computer_interface_parse_data();
            assert(out_count==FW_REPLY+5 && output[2]==FW_COMMAND && output[19]==FW_BUSY);
            assert(fw_matches(output+4,hello,FW_REQUEST)); out_count=0;
            frame(2,0); computer_interface_parse_data(); reply(0xfb);
            computer_interface_send_data(); assert(!requested && resets==1);
        }
        record=0;
#endif
        computer_interface_deactivate_setup();
        frame(2,0); computer_interface_poll_upgrade();
        assert(!requested && !out_count && resets==1);
        for(i=0;i<5;i++) {
            frame(FW_COMMAND,FW_REQUEST);
            memcpy(input+in_head-FW_REQUEST-1,hello,FW_REQUEST);
            if(!i) input[in_head-2]^=1;
            installed=i>1; held=i==2; transmitting=i==3;
            computer_interface_poll_upgrade();
            if(!i) assert(!out_count && !requested);
            else if(i<4) {
                assert(!requested && out_count==FW_REPLY+5 && output[2]==FW_COMMAND);
                assert(fw_matches(output+4,hello,FW_REQUEST));
                assert(output[19]==(i==1 ? FW_UNAVAILABLE : FW_BUSY)); out_count=0;
            }
        }
        assert(requested==1 && !out_count);
        computer_interface_activate_setup(); computer_interface_init();
        idle=0; computer_interface_send_data(); assert(resets==1);
        idle=1; computer_interface_send_data(); assert(resets==2);
        computer_interface_prepare_reset(); assert(!memcmp(handoff,hello,FW_REQUEST));
    }
#endif
    puts("Setup integration: deferred ACK/write, FIFO, overflow recovery, legacy boot rejection and controlled reset passed");
    return 0;
}
