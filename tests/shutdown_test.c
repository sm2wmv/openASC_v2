#include <stdint.h>
#include "front_panel/shutdown.h"
#include "front_panel/main.h"
#include "front_panel/ptt_engine.h"
#include "front_panel/display_handler.h"
#include "front_panel/led_control.h"
#include "internal_comm_commands.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
unsigned int main_flags;
static ptt_engine engine;
static struct_ptt config;
static uint32_t now;
static uint8_t setup,available=1,idle=1,full=1,busy=1;
static unsigned saves,clears,announcements,off,locks;
static unsigned aux_releases;
static uint8_t stop_pending;
static uint8_t remote_stop_blocked;
static unsigned remote_stop_calls;
uint8_t controller_remote_stop_all(void) { ++remote_stop_calls; return !remote_stop_blocked; }
static uint8_t serial_idle=1,delivery_failed;
static unsigned resets;
static unsigned setup_entries,setup_pings;
#ifdef OPENASC_GATEWAY
static uint8_t locked;
uint8_t gateway_locked(void) { return locked; }
#endif
static uint8_t cat_ready;
static uint8_t preamp_busy;
static unsigned preamp_releases;
unsigned char main_enter_setup_now(void) {
    assert(!engine.outputs && !engine.held && !status.selected_band && !busy && !stop_pending && idle && serial_idle && !delivery_failed);
    if(!cat_ready) return 0;
    setup=1; ++setup_entries; return 1;
}
void send_ping(void) { assert(!status.selected_band && !engine.outputs); ++setup_pings; idle=0; }
unsigned char sequencer_inputs_held(void) { return engine.held; }
unsigned char internal_comm_tx_idle(void) { return serial_idle; }
unsigned char internal_comm_check_critical_cmd_state(void) { return delivery_failed; }
unsigned char bus_check_critical_cmd_state(void) { return delivery_failed; }
void main_restart_now(void) { assert(!engine.outputs && !engine.held && serial_idle && !delivery_failed); ++resets; }
void event_aux1_button_released(void) { ++aux_releases; }
void event_aux2_button_released(void) { ++aux_releases; }
uint8_t rotator_stops_pending(void) { return stop_pending; }
uint32_t event_queue_time(void) { return now; }
void main_set_device_online(unsigned char value) { assert(!value); }
void main_update_ptt_status(void) { assert(setup || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))); }
void sequencer_lock_all(void) { ++locks; ptt_engine_lock(&engine,now); }
unsigned char radio_get_ptt_status(void) { return engine.outputs!=0; }
void main_save_settings(void) { assert(!engine.outputs); ++saves; }
unsigned char computer_interface_is_active(void) { return setup; }
void band_ctrl_change_band(unsigned char band) { assert(!band && !engine.outputs); status.selected_band=status.new_band=band; ++clears; }
uint8_t output_routes_busy(void) { return busy; }
uint8_t bus_allowed_to_send(void) { return available; }
uint8_t bus_tx_available(void) { return available; }
uint8_t bus_tx_idle(void) { return idle; }
uint8_t bus_get_address(void) { return 1; }
bus_result bus_add_tx_message(uint8_t f,uint8_t t,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *d)
{ assert(f==1 && !t && !flags && c==BUS_CMD_SHUTTING_DOWN && !n && !d); ++announcements; idle=0; return WMV_OK; }
unsigned char internal_comm_is_tx_queue_full(void) { return full; }
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *d)
{ assert(c==INT_COMM_PULL_THE_PLUG && !n && !d && !engine.outputs); ++off; return 1; }
void led_set_error(enum enum_led_state value) { assert(value==LED_STATE_ON); }
void display_handler_new_view(unsigned int view) { assert(view==(setup_requested() ? DISPLAY_HANDLER_VIEW_CONFIG_SPLASH : DISPLAY_HANDLER_VIEW_SHUTDOWN)); }
void display_handler_repaint(void) {}
static void advance(uint32_t delta)
{
    /* Normal periodic service; stalled-loop sequencing is tested separately. */
    do { if(delta) { ++now; --delta; } ptt_engine_poll(&engine,&config,0,now); } while(delta);
    shutdown_poll();
}
int main(int argc,char **argv)
{
    uint8_t timeout=argc>1 && !strcmp(argv[1],"timeout");
    setup=argc>1 && !strcmp(argv[1],"setup");
    now=UINT32_MAX-2000u;
    config.ptt_input=1;
    config.footswitch=(struct_ptt_sequencer){0,255,0,100,0,150,1,7};
    ptt_engine_input(&engine,PTT_ACTIVE_FOOTSWITCH,1); ptt_engine_poll(&engine,&config,1,now);
    if(argc>1 && !strncmp(argv[1],"preamp-",7)) {
        const uint8_t give_up=!strcmp(argv[1],"preamp-timeout");
        preamp_busy=1; busy=0; full=0; restart_request();
        assert(preamp_releases==1);
        advance(3000); assert(!resets); /* A held physical PTT still wins. */
        ptt_engine_input(&engine,PTT_ACTIVE_FOOTSWITCH,0); advance(0); advance(0);
        advance(9999); assert(!resets);
        if(!give_up) { preamp_busy=0; advance(0); }
        else advance(1);
        assert(resets==1 && !off);
        puts("Controlled restart waits for preamp restoration, bounded after TX release");
        return 0;
    }
    if(argc>1 && !strncmp(argv[1],"live-setup",10)) {
        status.selected_band=status.new_band=5;
        main_flags=(1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE)|
            (1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE);
        setup_request(); setup_request();
        assert(setup_requested() && !restart_requested() && locks==1 && aux_releases==2 && !main_flags);
        advance(2549); assert(!clears && !setup && !saves && status.selected_band==5);
        advance(20000); assert(!clears && !setup && !saves);
        ptt_engine_input(&engine,PTT_ACTIVE_FOOTSWITCH,0); advance(0);
        assert(clears==1 && saves==1 && !status.selected_band && !setup);
        delivery_failed=1; advance(20000); assert(!setup && !setup_pings);
        if(!strcmp(argv[1],"live-setup-failure")) {
            shutdown_request(); assert(!setup_requested()); full=0;
            advance(0); advance(10000); advance(0); advance(0);
            assert(off==1 && !setup_entries && !resets);
        } else {
            delivery_failed=0; busy=0; status.curr_critical_cmd_state=0; stop_pending=1;
            advance(0); assert(!setup_pings); stop_pending=0; available=0;
            advance(0); advance(20000); assert(!setup_pings && !setup);
            available=1; advance(0); assert(setup_pings==1);
            advance(0); assert(!setup); /* Final PING must physically leave the bus. */
            idle=1; serial_idle=0; advance(20000); assert(!setup);
            serial_idle=1; delivery_failed=1; advance(0); assert(!setup);
            delivery_failed=0; advance(0); assert(!setup); /* CAT bytes still draining. */
            cat_ready=1; advance(0);
            assert(setup && setup_entries==1 && !resets && !off && !setup_requested());
            assert(!(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)));
            setup_request(); advance(0); assert(setup_entries==1 && saves==1);
            restart_request(); advance(0); advance(0); assert(resets==1 && saves==1);
        }
        puts("Live setup: held PTT and full release tails, band clear, ACK/rotator/link/CAT drains, no timeout bypass, band-free PING and setup exit passed");
        return 0;
    }
    if(argc>1 && !strncmp(argv[1],"restart",7)) {
        setup=!strcmp(argv[1],"restart-setup");
        main_flags=(1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE)|
            (1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE)|(1u<<FLAG_POLL_EXT_DEVICES);
        remote_stop_blocked=1;
        restart_request(); restart_request(); assert(locks==1 && restart_requested() && aux_releases==2 && remote_stop_calls==1);
        assert(main_flags==(1u<<FLAG_POLL_EXT_DEVICES)); /* Offline previews cannot leave restart waiting forever. */
        advance(2549); assert(!resets && !saves);
        advance(20000); assert(!resets && !saves); /* Held PTT still blocks reset after the full tail. */
        ptt_engine_input(&engine,PTT_ACTIVE_FOOTSWITCH,0); advance(0);
        assert(!saves && !clears && !announcements && !off); /* Restart retains the last saved runtime settings. */
        busy=0; status.curr_critical_cmd_state=0; advance(0); advance(0); assert(!resets && remote_stop_calls>1);
        remote_stop_blocked=0; serial_idle=0; advance(0); advance(0); assert(!resets);
        serial_idle=1; delivery_failed=1; advance(20000); assert(!resets);
        if(!strcmp(argv[1],"restart-failure")) {
            advance(20000); assert(!resets && !off && !announcements);
            shutdown_request(); assert(!restart_requested());
            full=0; advance(0); advance(10000); advance(0); advance(0);
            assert(off==1 && !resets); /* A stalled restart never disables the power button. */
        } else {
            delivery_failed=0; idle=0; advance(0); assert(!resets);
            idle=1;
#ifdef OPENASC_GATEWAY
            locked=1; advance(60000); assert(!resets && !off);
            locked=0;
#endif
            advance(0); assert(resets==1);
            restart_request(); advance(0); assert(resets==1 && locks==1);
        }
        puts("Controlled restart: pending UI previews cancelled, PTT release/full tails, drained links, setup preservation and no failure timeout bypass passed");
        return 0;
    }
    shutdown_request(); shutdown_request(); assert(locks==1 && aux_releases==2);
    advance(2549); assert(!saves && !off && !clears);
    advance(1); assert(saves==1 && clears==!setup && !off);
    advance(450); assert(!off);
    if(!setup) {
        if(timeout) {
            available=0; advance(9549); assert(!off);
            advance(1); advance(0); advance(0); assert(!off);
        } else {
            busy=0; status.curr_critical_cmd_state=1; advance(0); assert(!announcements);
            status.curr_critical_cmd_state=0; stop_pending=1; advance(0); assert(!announcements);
            stop_pending=0; advance(0); advance(0); assert(announcements==1);
            advance(50); assert(!off); idle=1; advance(0); assert(!off);
        }
    }
    full=0; advance(0); assert(off==1);
    advance(20000); shutdown_request(); advance(0); assert(off==1 && saves==1 && locks==1);
    puts("Shutdown: full PTT tail, wrap, route/ACK settling, offline deadline, queue pressure and idempotence passed");
    return 0;
}
/* No preamp transaction in the unrelated relay/shutdown fixtures. */
unsigned char cat_preamp_busy(void) { return preamp_busy; }
void cat_preamp_release(uint32_t now) { (void)now; ++preamp_releases; }
