/* Real new route worker/WMV sender -> original WMV receiver/driver handlers.
 * Normal mixed-version operation is separate from known legacy driver bugs. */
#include "legacy_driver_adapter.h"
#include "front_panel/output_routes.h"
#include "front_panel/main.h"
#include "motherboard/controller.h"
#include "wmv_bus/bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static wmv_bus panel;
static mb_controller motherboard;
static uint32_t now;
static uint8_t transmitting;
static unsigned startup_clears,commands;
static uint32_t steady_outputs;
static uint8_t delta_trace,delta_count;
uint32_t event_queue_time(void) { return now; }
uint8_t main_get_ptt_interlock_input(void) { return 1; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char sequencer_inputs_held(void) { return transmitting; }
void main_update_critical_list(void) {}
void error_handler_set(unsigned char type,unsigned char active,unsigned int data)
{ (void)type; (void)active; (void)data; assert(0); }
unsigned char bus_get_address(void) { return 2; }
unsigned char bus_allowed_to_send(void) { return panel.synchronized; }
unsigned char bus_tx_available(void) { return BUS_TX_QUEUE_SIZE-panel.tx_count; }
unsigned char bus_check_critical_cmd_state(void) { return wmv_critical_pending(&panel); }
unsigned char internal_comm_is_tx_queue_full(void) { return 0; }
unsigned char internal_comm_check_critical_cmd_state(void) { return 0; }
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ assert(mb_command(&motherboard,c,n,(uint8_t*)data)==MB_APPLIED); return 1; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *data)
{
    wmv_message m={0};
    wmv_result result;
    assert(from==2 && to==3 && flags==WMV_ACK_REQUEST && n<=WMV_PAYLOAD_MAX);
    if(delta_trace) {
        assert(n==1 && delta_count<2);
        assert(c==(delta_count ? 0x18 : 0x17) && data[0]==(delta_count ? 5 : 4));
        ++delta_count;
    }
    m.from_addr=from; m.to_addr=to; m.flags=flags; m.cmd=c; m.length=n;
    if(n) memcpy(m.data,data,n);
    result=wmv_send(&panel,&m);
    if(result==WMV_OK) { ++commands; if(c==0x21) ++startup_clears; }
    return result;
}
static void feed_panel(const uint8_t *frame,uint8_t length)
{ uint8_t i; for(i=0;i<length;++i) wmv_rx_byte(&panel,frame[i]); }
static void sync_bus(void)
{
    uint8_t frame[WMV_FRAME_MAX],n;
    wmv_message sync={9,0,0,0,WMV_SYNC,1,{25}};
    n=wmv_encode(&sync,frame); feed_panel(frame,n); legacy_driver_feed(frame,n);
}
static void step(void)
{
    uint8_t frame[WMV_FRAME_MAX],n,i;
    ++now;
    if(!(now%1000u)) sync_bus();
    output_routes_poll();
    for(i=0;i<8;++i) {
        wmv_tick(&panel); legacy_driver_tick();
        if((n=wmv_next_tx(&panel,frame))) { legacy_driver_feed(frame,n); wmv_tx_complete(&panel); }
        if((n=legacy_driver_service(frame))) feed_panel(frame,n);
        assert((legacy_driver_outputs()&steady_outputs)==steady_outputs);
    }
    assert(!panel.critical_failed);
}
static void drain(void)
{
    unsigned limit=5000;
    while((output_routes_busy() || panel.tx_count) && --limit) step();
    assert(limit && !panel.tx_count);
}
static void select_output(uint8_t group,uint8_t output,uint8_t address)
{
    uint8_t route[]={output,255,address};
    assert(output_route_set(group,route,sizeof route)); drain();
}
int main(void)
{
    static const uint8_t groups[]={ROUTE_ANT,ROUTE_RX_ANT,ROUTE_RX_BAND,ROUTE_BAND,
        ROUTE_SUBMENU1,ROUTE_SUBMENU2,ROUTE_SUBMENU3,ROUTE_SUBMENU4};
    uint8_t group,output;
    unsigned before;
    wmv_init(&panel,2,0,0); legacy_driver_init(); mb_init(&motherboard); sync_bus();
    output_routes_startup(100);
    /* A route is sufficient discovery even if no driver PING was received. */
    select_output(ROUTE_ANT,1,3);
    assert(startup_clears==1 && legacy_driver_outputs()==1);
    output_route_clear(ROUTE_ANT); drain();
    for(group=0;group<sizeof groups;++group) {
        for(output=1;output<=20;++output) {
            select_output(groups[group],output,3);
            assert(legacy_driver_outputs()==(UINT32_C(1)<<(output-1u)));
        }
        output_route_clear(groups[group]); drain(); assert(!legacy_driver_outputs());
    }
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,3,4,255,3},5)); drain();
    steady_outputs=(1u<<1)|(1u<<2); delta_trace=1; before=commands;
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,3,5,255,3},5)); drain();
    assert(commands==before+2 && delta_count==2);
    assert(legacy_driver_outputs()==(steady_outputs|(1u<<4)));
    delta_trace=0; steady_outputs=0; output_route_clear(ROUTE_BAND); drain();
    /* Changes can cross from the external driver to the rewritten motherboard. */
    select_output(ROUTE_ANT,20,3); select_output(ROUTE_ANT,12,0);
    assert(!legacy_driver_outputs() && motherboard.outputs==(1u<<11));
    select_output(ROUTE_ANT,1,3); assert(!motherboard.outputs && legacy_driver_outputs()==1);
    transmitting=1;
    assert(!output_route_set(ROUTE_ANT,(uint8_t[]){2,255,3},3));
    before=commands;
    for(output=0;output<100;++output) { output_routes_discovered(3); step(); }
    assert(commands==before && legacy_driver_outputs()==1 && startup_clears==1);
    select_output(ROUTE_RX_ANT,20,3);
    assert(legacy_driver_outputs()==(1u|(UINT32_C(1)<<19)) && !output_routes_critical_busy());
    {
        uint32_t started=now;
        select_output(ROUTE_RX_ANT,19,3);
        assert(now-started<CRITICAL_CMD_CHANGE_TAIL_TIME && legacy_driver_outputs()==(1u|(UINT32_C(1)<<18)));
    }
    output_route_clear(ROUTE_RX_ANT); drain(); assert(legacy_driver_outputs()==1);
    transmitting=0; output_route_clear(ROUTE_ANT); drain();
    /* Current acknowledged 0x25 setup works with the original receiver even
     * without a preceding panel PING. Single-input PTT edges use old handlers. */
    select_output(ROUTE_TX_COMB,1,3); select_output(ROUTE_RX_COMB,2,3);
    assert(legacy_driver_mode(0)==2 && legacy_driver_outputs()==2);
    legacy_driver_ptt(0,1); assert(legacy_driver_outputs()==1);
    legacy_driver_ptt(0,0); assert(legacy_driver_outputs()==2);
    select_output(ROUTE_TX_COMB,3,3); select_output(ROUTE_RX_COMB,4,3);
    legacy_driver_ptt(0,1); assert(legacy_driver_outputs()==4);
    legacy_driver_ptt(0,0); assert(legacy_driver_outputs()==8);
    output_route_clear(ROUTE_TX_COMB); output_route_clear(ROUTE_RX_COMB); drain();
    assert(!legacy_driver_outputs() && !legacy_driver_mode(0));
    /* Record the deliberate limitation: original 0x21 clears physical outputs
     * but leaves saved TX/RX state. Testing full restart recovery needs an update. */
    select_output(ROUTE_TX_COMB,1,3); select_output(ROUTE_RX_COMB,2,3);
    output_routes_startup(now+100); output_routes_discovered(3); drain();
    assert(!legacy_driver_outputs() && legacy_driver_mode(0)==2);
    assert(legacy_driver_combo_owner(1,1)==2 && legacy_driver_combo_owner(0,2)==2);
    legacy_driver_ptt(0,1); assert(legacy_driver_outputs()==1);
    puts("Mixed firmware: new panel/motherboard with original WMV receiver and driver handlers passed all output groups, 20 GPIO outputs, handoffs, TX/RX selections and legacy ACKs; retained TX/RX restart limitation confirmed");
    return 0;
}
