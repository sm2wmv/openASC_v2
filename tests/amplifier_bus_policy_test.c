/* Real shared bus path: local/remote callers cannot bypass amplifier power state. */
#include "front_panel/main.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
struct_status status;
static unsigned errors;
static uint8_t enabled=1;
unsigned char main_get_amp_ctrl_enabled(void) { return enabled; }
unsigned char main_get_amp_addr(void) { return 13; }
void main_update_critical_list(void) {}
void error_handler_set(unsigned char type,unsigned char active,unsigned int value)
{ (void)type; (void)active; (void)value; ++errors; }
void bus_port_init(void) {}
void bus_port_poll(void) {}
void bus_ping_init(void) {}
static void reset(void)
{
    uint8_t frame[WMV_FRAME_MAX],i,n;
    const wmv_message sync={1,0,0,0,WMV_SYNC,1,{25}};
    bus_set_address(7); bus_init(); errors=0;
    n=wmv_encode(&sync,frame);
    for(i=0;i<n;++i) wmv_rx_byte(&bus_instance,frame[i]);
    bus_instance.occupied=0; bus_instance.slot_active=1;
}
static bus_result send(uint8_t address,uint8_t command)
{ return bus_add_tx_message(7,address,WMV_ACK_REQUEST,command,1,(uint8_t[]){0}); }
int main(void)
{
    const uint8_t commands[]={0x41,0x42,0x43,0x46,0x47,0x48,BUS_CMD_ASCII_DATA};
    uint8_t i,frame[WMV_FRAME_MAX];
    reset(); status.amp_flags=0;
    for(i=0;i<sizeof commands;++i) assert(send(13,commands[i])==WMV_BLOCKED);
    assert(!bus_instance.tx_count && !bus_check_critical_cmd_state());
    bus_check_tx_status(); assert(!errors);
    assert(send(13,BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS)==WMV_OK);
    assert(bus_next_tx(frame) && frame[3]==13 && frame[6]==0x40);
    wmv_tx_complete(&bus_instance);
    reset(); status.amp_flags=1u<<AMP_STATUS_MAINS;
    for(i=0;i<sizeof commands;++i) assert(send(13,commands[i])==WMV_OK);
    assert(send(4,0x80)==WMV_OK);
    status.amp_flags=0;
    assert(bus_next_tx(frame) && frame[3]==4 && frame[6]==0x80 && bus_instance.tx_count==1);
    wmv_tx_complete(&bus_instance);
    reset(); status.amp_flags=1u<<AMP_STATUS_MAINS;
    assert(send(13,0x43)==WMV_OK && send(4,0x80)==WMV_OK);
    assert(bus_next_tx(frame) && frame[3]==13);
    status.amp_flags=0;
    assert(!bus_next_tx(frame) && bus_instance.tx_count==2); /* Finish active UART frame. */
    wmv_tx_complete(&bus_instance);
    assert(bus_instance.waiting_ack);
    assert(bus_next_tx(frame) && frame[3]==4 && bus_instance.attempts==1);
    assert(!bus_instance.stats.retries && !bus_instance.faults && !bus_instance.failure.reason);
    wmv_tx_complete(&bus_instance);
    {
        const wmv_message late_ack={13,7,0,0,WMV_ACK,0,{0}};
        uint8_t n=wmv_encode(&late_ack,frame);
        for(i=0;i<n;++i) wmv_rx_byte(&bus_instance,frame[i]);
        assert(bus_instance.tx_count==1 && bus_instance.waiting_ack); /* Other recipient still pending. */
    }
    reset(); enabled=0;
    assert(send(13,0x43)==WMV_OK); /* Unassigned amplifier address has no special policy. */
    puts("Amplifier bus policy: OFF permits only mains-on, all caller paths filtered, queued work/retries cancelled between frames, other destinations preserved");
    return 0;
}
