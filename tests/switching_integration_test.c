/* Exercise real routing, framing, sequencer and both output-command handlers.
 * Transport timing is stepped; this is not an electrical/relay simulation. */
#include "front_panel/output_routes.h"
#include "front_panel/main.h"
#include "front_panel/ptt_engine.h"
#include "driver_unit_v2/main.h"
#include "motherboard/controller.h"
#include "serial_link.h"
#include "wmv_bus/bus_ping.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
uint8_t PORTA,PORTB,PORTC,PORTD,PORTF,PORTG;
static serial_link local,board;
static sl_message lt[8],lr[8],bt[8],br[8];
static wmv_bus network,driver;
static mb_controller motherboard;
static ptt_engine ptt;
static struct_ptt timing;
static uint32_t now,last_mb_clear,last_driver_clear,first_mb_set,first_driver_set;
static uint8_t service_mb=1,service_driver=1,watch;
uint32_t event_queue_time(void) { return now; }
uint8_t main_get_ptt_interlock_input(void) { return 1; }
unsigned char radio_get_ptt_status(void) { return ptt.outputs; }
void main_update_critical_list(void) { status.curr_critical_cmd_state=1; }
void error_handler_set(unsigned char type,unsigned char active,unsigned int data)
{ (void)type;(void)active;(void)data; assert(0); }
unsigned char bus_get_address(void) { return 1; }
unsigned char bus_allowed_to_send(void) { return network.synchronized; }
unsigned char bus_tx_available(void) { return BUS_TX_QUEUE_SIZE-network.tx_count; }
unsigned char bus_check_critical_cmd_state(void) { return wmv_critical_pending(&network); }
unsigned char internal_comm_is_tx_queue_full(void) { return local.tx_count==local.tx_capacity; }
unsigned char internal_comm_check_critical_cmd_state(void) { return sl_critical_pending(&local); }
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ return sl_send(&local,c,n,data); }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *data)
{
    wmv_message m={0}; m.from_addr=from; m.to_addr=to; m.flags=flags; m.cmd=c; m.length=n;
    if(n) memcpy(m.data,data,n);
    return wmv_send(&network,&m);
}
static uint8_t busy(void)
{ return output_routes_busy() || wmv_critical_pending(&network) || sl_critical_pending(&local); }
static void serial_feed(serial_link *link,const uint8_t *bytes,uint8_t n)
{ uint8_t i; for(i=0;i<n;++i) sl_rx_byte(link,bytes[i]); }
static void bus_feed(wmv_bus *link,const uint8_t *bytes,uint8_t n)
{ uint8_t i; for(i=0;i<n;++i) wmv_rx_byte(link,bytes[i]); }
static void step(void)
{
    uint8_t frame[SL_FRAME_MAX],wire[WMV_FRAME_MAX],n,i;
    sl_message sm;
    wmv_message wm;
    ++now; sl_tick(&local); sl_tick(&board);
    if(!(now%1000u)) {
        wmv_message sync={9,0,0,0,WMV_SYNC,1,{25}};
        n=wmv_encode(&sync,wire); bus_feed(&network,wire,n); bus_feed(&driver,wire,n);
    }
    output_routes_poll();
    if((n=sl_next_tx(&local,frame))) { serial_feed(&board,frame,n); sl_tx_complete(&local); }
    if(service_mb) {
        while(sl_receive(&board,&sm)) {
            uint16_t old=motherboard.outputs;
            assert(mb_command(&motherboard,sm.cmd,sm.length,(uint8_t*)sm.data)==MB_APPLIED);
            if(old && !motherboard.outputs) last_mb_clear=now;
            if(watch && !old && motherboard.outputs && !first_mb_set) first_mb_set=now;
        }
        if((n=sl_next_tx(&board,frame))) { serial_feed(&local,frame,n); sl_tx_complete(&board); }
    }
    for(i=0;i<8;++i) {
        wmv_tick(&network); wmv_tick(&driver);
        if((n=wmv_next_tx(&network,wire))) { bus_feed(&driver,wire,n); wmv_tx_complete(&network); }
        if(service_driver) {
            while(wmv_peek(&driver,&wm)) {
                uint32_t old=driver_status.driver_output_state;
                if(!driver_message_ready(&wm) || !wmv_consume(&driver,&wm)) break;
                bus_parse_message(&wm);
                if(old && !driver_status.driver_output_state) last_driver_clear=now;
                if(watch && !old && driver_status.driver_output_state && !first_driver_set) first_driver_set=now;
            }
        }
        /* Physical bus service continues even when the foreground is held. */
        if((n=wmv_next_tx(&driver,wire))) { bus_feed(&network,wire,n); wmv_tx_complete(&driver); }
    }
    ptt_engine_poll(&ptt,&timing,!busy(),now);
}
static void run(uint16_t duration) { while(duration--) step(); }
static void drain(void)
{ unsigned limit=5000; while(busy() && --limit) step(); assert(limit); run(250); }
int main(void)
{
    uint8_t wire[WMV_FRAME_MAX],n;
    wmv_message sync={9,0,0,0,WMV_SYNC,1,{25}};
    sl_init(&local,lt,8,lr,8,15,100,6); sl_init(&board,bt,8,br,8,15,100,6);
    wmv_init(&network,1,0,0); wmv_init(&driver,2,0,0);
    driver.defer_critical_ack=1;
    n=wmv_encode(&sync,wire); bus_feed(&network,wire,n); bus_feed(&driver,wire,n);
    mb_init(&motherboard); driver_control_init(); bus_ping_init();
    timing.ptt_input=1; timing.footswitch.active=7;
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){1,255,0},3)); drain(); assert(motherboard.outputs==1);
    watch=1; service_mb=0;
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){9,255,2},3));
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,1);
    run(350); assert(motherboard.outputs==1 && !driver_status.driver_output_state && !ptt.outputs);
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){20,255,2},3));
    service_mb=1; drain();
    assert(!motherboard.outputs && driver_status.driver_output_state==(UINT32_C(1)<<19));
    assert(first_driver_set-last_mb_clear>=CRITICAL_CMD_CHANGE_TAIL_TIME && !ptt.outputs);
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,0); step();
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,1); step(); assert(ptt.outputs==15);
    assert(!output_route_set(ROUTE_ANT,(uint8_t[]){12,255,0},3));
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,0); step(); assert(!ptt.outputs);
    first_mb_set=0;
    driver_status.ptt_interlock_input[0]=1; driver_poll_ptt(1u<<6);
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){12,255,0},3)); run(250);
    assert(!motherboard.outputs && driver_status.driver_output_state==(UINT32_C(1)<<19));
    assert(wmv_critical_pending(&network) && !driver.reply_count);
    driver_poll_ptt(0); drain(); assert(motherboard.outputs==(1u<<11) && !driver_status.driver_output_state);
    assert(first_mb_set-last_driver_clear>=CRITICAL_CMD_CHANGE_TAIL_TIME);
    driver_status.ptt_interlock_input[0]=0;
    output_route_clear(ROUTE_ANT); drain();
    /* No PING has supplied the mapping. The acknowledged legacy setup command
     * must establish it before the driver enters TX/RX mode. */
    assert(!get_ptt_interlock_input(1));
    output_route_set(ROUTE_TX_COMB,(uint8_t[]){1,255,2},3);
    output_route_set(ROUTE_RX_COMB,(uint8_t[]){2,255,2},3); drain();
    assert(get_ptt_interlock_input(1)==1 && driver_status.driver_output_state==2);
    driver_poll_ptt(1u<<6); assert(driver_status.driver_output_state==1);
    driver_poll_ptt(0); assert(driver_status.driver_output_state==2);
    output_route_clear(ROUTE_TX_COMB); output_route_clear(ROUTE_RX_COMB); drain();
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){19,255,2},3)); drain();
    service_driver=0; assert(output_route_set(ROUTE_ANT,(uint8_t[]){1,255,0},3)); run(700);
    assert(network.critical_failed && !motherboard.outputs);
    network.faults=0; run(500); assert(busy() && !motherboard.outputs && !ptt.outputs);
    puts("Switching integration: real WMV/serial delivery, motherboard/driver outputs, delayed and lost ACKs, relay settling, rapid changes and held PTT passed");
    return 0;
}
