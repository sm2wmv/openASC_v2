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
static unsigned startup_local_clears,startup_bus_clears;
static uint32_t startup_driver_clear;
uint32_t event_queue_time(void) { return now; }
uint8_t main_get_ptt_interlock_input(void) { return 1; }
unsigned char radio_get_ptt_status(void) { return ptt.outputs; }
unsigned char sequencer_inputs_held(void) { return ptt.held; }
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
{
    uint8_t accepted=sl_send(&local,c,n,data);
    if(accepted && c==0x21) ++startup_local_clears;
    return accepted;
}
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *data)
{
    wmv_message m={0}; m.from_addr=from; m.to_addr=to; m.flags=flags; m.cmd=c; m.length=n;
    if(n) memcpy(m.data,data,n);
    {
        wmv_result result=wmv_send(&network,&m);
        if(result==WMV_OK && c==0x21) ++startup_bus_clears;
        return result;
    }
}
static uint8_t busy(void)
{ return output_routes_critical_busy() || wmv_critical_pending(&network) || sl_critical_pending(&local); }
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
                if(wm.cmd==0x21) startup_driver_clear=now;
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
static void driver_command(uint8_t owner,uint8_t command,uint8_t length,const uint8_t *data)
{
    BUS_MESSAGE m={0}; m.from_addr=owner; m.cmd=command; m.length=length;
    if(length) memcpy(m.data,data,length);
    assert(driver_message_ready(&m)); bus_parse_message(&m);
}
static void startup(const char *mode)
{
    unsigned i,before;
    now=UINT32_MAX-50u;
    assert(mb_command(&motherboard,0x16,1,(uint8_t[]){3})==MB_APPLIED);
    driver_command(1,0x25,2,(uint8_t[]){1,0}); driver_command(3,0x25,2,(uint8_t[]){3,1});
    driver_command(1,0x12,1,(uint8_t[]){20}); driver_command(1,0x14,1,(uint8_t[]){19}); driver_command(1,0x10,0,0);
    driver_command(3,0x12,1,(uint8_t[]){10}); driver_command(3,0x14,1,(uint8_t[]){11}); driver_command(3,0x10,0,0);
    driver_poll_ptt(1u<<4); /* Another radio is transmitting throughout recovery. */
    output_routes_startup(now+100u);
    if(strcmp(mode,"startup-no-ping")) for(i=0;i<100;++i) output_routes_discovered(2);
    output_routes_discovered(1); output_routes_discovered(255); /* Never clear self/broadcast-invalid addresses. */
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){12,255,0},3));
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){18,255,2},3));
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,1); run(250);
    assert(!startup_local_clears && !startup_bus_clears && motherboard.outputs==4 && !ptt.outputs);
    assert(driver_status.driver_output_state==((UINT32_C(1)<<18)|(1u<<9)));
    if(!strcmp(mode,"startup-wmv-failure")) service_driver=0;
    if(!strcmp(mode,"startup-uart-failure")) service_mb=0;
    watch=1; first_mb_set=0;
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,0);
    if(!service_driver || !service_mb) {
        run(1500);
        assert(busy() && !ptt.outputs && (network.critical_failed || local.critical_failed));
        assert(!(motherboard.outputs&(1u<<11)) && !(driver_status.driver_output_state&(UINT32_C(1)<<17)));
        network.faults=local.faults=0; run(500); assert(busy() && !ptt.outputs);
    } else {
        drain();
        assert(startup_local_clears==1 && startup_bus_clears==1);
        assert(motherboard.outputs==(1u<<11));
        assert(driver_status.driver_output_state==((UINT32_C(1)<<17)|(1u<<9)));
        assert(driver_status.txrx_mode_enabled[0]==0 && driver_status.txrx_mode_enabled[1]==3);
        assert(driver_status.driver_output_owner_tx_comb[19]==0 && driver_status.driver_output_owner_rx_comb[18]==0);
        assert(driver_status.driver_output_owner_tx_comb[9]==3 && driver_status.driver_output_owner_rx_comb[10]==3);
        assert(first_mb_set-startup_driver_clear>=RELAY_RELEASE_DELAY_MS);
        assert(first_mb_set-last_mb_clear>=RELAY_RELEASE_DELAY_MS);
        before=network.stats.tx_frames;
        for(i=0;i<100;++i) { output_routes_discovered(2); run(10); }
        assert(startup_bus_clears==1 && network.stats.tx_frames==before); /* Repeated PINGs add no traffic. */
        ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,1); step(); assert(ptt.outputs==15);
        output_routes_discovered(4); run(100);
        assert(ptt.outputs==15 && startup_bus_clears==1 && !busy()); /* Late peer does not interrupt TX. */
        ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,0); step(); run(10);
        assert(!ptt.outputs && busy() && startup_bus_clears==2);
    }
    puts("Startup recovery: retained motherboard/driver outputs, owner isolation during another radio's TX, held PTT, ACK failures, settling, clock wrap and bounded traffic passed");
}
int main(int argc,char **argv)
{
    uint8_t wire[WMV_FRAME_MAX],n;
    wmv_message sync={9,0,0,0,WMV_SYNC,1,{25}};
    sl_init(&local,lt,8,lr,8,15,100,6); sl_init(&board,bt,8,br,8,15,100,6);
    wmv_init(&network,1,0,0); wmv_init(&driver,2,0,0);
    driver.defer_critical_ack=1;
    n=wmv_encode(&sync,wire); bus_feed(&network,wire,n); bus_feed(&driver,wire,n);
    mb_init(&motherboard); driver_control_init(); bus_ping_init();
    timing.ptt_input=1; timing.footswitch.active=7;
#ifdef WMV_TRANSACTIONS
    if(argc>1 && (!strcmp(argv[1],"expired-ptt") || !strcmp(argv[1],"invalid-output"))) {
        uint8_t output=!strcmp(argv[1],"expired-ptt") ? 1 : 21;
        driver_status.ptt_interlock_input[0]=1;
        if(output==1) driver_poll_ptt(1u<<6);
        assert(bus_add_tx_message(1,2,WMV_ACK_REQUEST,0x16,1,&output)==WMV_OK);
        run(700);
        assert(network.critical_failed && network.stats.exhausted==1 && network.failure.attempts==8);
        assert(!driver.rx_count && !driver.reply_count && !driver_status.driver_output_state);
        driver_poll_ptt(0); run(1000);
        assert(!driver_status.driver_output_state && !ptt.outputs && busy());
        puts("WMV2 driver: failed command never switched a relay after release");
        return 0;
    }
#endif
    if(argc>1) { startup(argv[1]); return 0; }
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){1,255,0},3)); drain(); assert(motherboard.outputs==1);
    watch=1; service_mb=0;
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){9,255,2},3));
    ptt_engine_input(&ptt,PTT_ACTIVE_FOOTSWITCH,1);
    run(350); assert(motherboard.outputs==1 && !driver_status.driver_output_state && !ptt.outputs);
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){20,255,2},3));
    service_mb=1; drain();
    assert(!motherboard.outputs && driver_status.driver_output_state==(UINT32_C(1)<<19));
    assert(first_driver_set-last_mb_clear>=RELAY_RELEASE_DELAY_MS && !ptt.outputs);
    assert(first_driver_set-last_mb_clear<100u); /* No old 200 ms pause in this simulated link. */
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
    assert(first_mb_set-last_driver_clear>=RELAY_RELEASE_DELAY_MS);
    assert(first_mb_set-last_driver_clear<100u);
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
#ifdef WMV_TRANSACTIONS
    /* Restoring foreground service after the sender failed must never
     * energize or clear contacts from an expired reliable request. */
    service_driver=1; run(100);
    assert(driver_status.driver_output_state==(UINT32_C(1)<<18));
#endif
    puts("Switching integration: real WMV/serial delivery, motherboard/driver outputs, delayed and lost ACKs, relay settling, rapid changes and held PTT passed");
    return 0;
}
