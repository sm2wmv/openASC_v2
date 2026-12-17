/* SPDX-License-Identifier: GPL-3.0-or-later
 * Shutdown owns its deadlines; it cannot be lost in the general event queue.
 */
#include "shutdown.h"
#include "main.h"
#include "computer_interface.h"
#ifdef OPENASC_GATEWAY
#include "gateway_port.h"
#endif
#include "radio_interface.h"
#include "cat_preamp.h"
#include "sequencer.h"
#include "band_ctrl.h"
#include "output_routes.h"
#include "rotator_commands.h"
#include "controller_remote.h"
#include "display_handler.h"
#include "led_control.h"
#include "event_handler.h"
#include "../event_queue.h"
#include "../internal_comm.h"
#include "../internal_comm_commands.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
extern unsigned int main_flags;
enum { INACTIVE, RELEASE_PTT, DRAIN_ROUTES, ANNOUNCE, POWER_OFF, DONE };
enum { REQUEST_POWER_OFF, REQUEST_RESTART, REQUEST_SETUP };
static uint8_t phase,restarting;
static uint32_t minimum, deadline;
static uint8_t expired(uint32_t now,uint32_t due) { return (int32_t)(now-due)>=0; }
static void request(uint8_t restart)
{
    if(restart==REQUEST_SETUP && computer_interface_is_active()) return;
    if(phase) {
        /* A failed recovery may hold restart indefinitely. Keep the physical
         * power button's existing bounded shutdown available in that state. */
        if(restarting && !restart && phase!=DONE) {
            restarting=0; phase=RELEASE_PTT; minimum=event_queue_time()+3000u;
            display_handler_repaint();
        }
        return;
    }
    restarting=restart;
    status.function_status|=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
    cat_preamp_release(event_queue_time());
    /* Offline input service will not commit knob previews. Cancel only those
     * pending UI choices; the route worker still drains every accepted command. */
    main_flags&=~((1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE)|
                  (1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE));
    /* Local held rotation buttons cease to be polled once the UI goes offline. */
    event_aux1_button_released(); event_aux2_button_released();
    controller_remote_stop_all();
    main_set_device_online(0);
    main_update_ptt_status();
    sequencer_lock_all();
    minimum=event_queue_time()+(restart ? 0u : 3000u);
    phase=RELEASE_PTT;
    display_handler_new_view(restart==REQUEST_SETUP ? DISPLAY_HANDLER_VIEW_CONFIG_SPLASH : DISPLAY_HANDLER_VIEW_SHUTDOWN);
    display_handler_repaint();
}
void shutdown_request(void) { request(0); }
void restart_request(void) { request(1); }
unsigned char restart_requested(void) { return restarting==REQUEST_RESTART; }
void setup_request(void) { request(REQUEST_SETUP); }
unsigned char setup_requested(void) { return restarting==REQUEST_SETUP; }
void shutdown_poll(void)
{
    uint32_t now=event_queue_time();
#ifdef OPENASC_GATEWAY
    /* A peer can acquire the station hold after the USB request was
     * accepted, while routes or PTT are still draining. Keep servicing it. */
    if(restarting && gateway_locked()) return;
#endif
    switch(phase) {
    case RELEASE_PTT:
        /* Never trade a radio/amplifier release tail for a power-off timeout. */
        if(radio_get_ptt_status() || (restarting && sequencer_inputs_held())) return;
        /* Preserve the original distinction: power-off saves runtime settings,
         * Restart reloads the last saved values. Live setup saves on entry,
         * but its exit must not overwrite newly programmed settings. */
        if(!restarting || (restarting==REQUEST_SETUP && !computer_interface_is_active())) main_save_settings();
        deadline=now+10000u;
        if(computer_interface_is_active()) phase=POWER_OFF;
        else {
            if(restarting!=REQUEST_RESTART) band_ctrl_change_band(BAND_UNDEFINED);
            phase=DRAIN_ROUTES;
        }
        break;
    case DRAIN_ROUTES:
        if(!expired(now,minimum)) return;
        if((restarting || !expired(now,deadline)) &&
           (!controller_remote_stop_all() || output_routes_busy() || rotator_stops_pending() || status.curr_critical_cmd_state)) return;
        if(restarting==REQUEST_RESTART) { phase=POWER_OFF; break; }
        /* A disconnected driver must not prevent the power button working
         * forever. Give cleanup ten seconds after PTT has fully released. */
        phase=ANNOUNCE;
        break;
    case ANNOUNCE:
        if(restarting==REQUEST_SETUP) {
            if(bus_allowed_to_send() && bus_tx_available()) { send_ping(); phase=POWER_OFF; }
            break;
        }
        if(bus_allowed_to_send() && bus_tx_available() &&
           bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_SHUTTING_DOWN,0,0)==WMV_OK)
            phase=POWER_OFF;
        else if(expired(now,deadline)) phase=POWER_OFF;
        break;
    case POWER_OFF:
        if(!expired(now,minimum) || radio_get_ptt_status()) return;
        if(!computer_interface_is_active() && !expired(now,deadline) && cat_preamp_busy()) return;
        if(restarting) {
            if(sequencer_inputs_held() || !internal_comm_tx_idle() || internal_comm_check_critical_cmd_state()) return;
            if(!controller_remote_stop_all() || rotator_stops_pending() || !bus_tx_idle()) return;
            if(!computer_interface_is_active() &&
               (bus_check_critical_cmd_state() || output_routes_busy() || status.curr_critical_cmd_state)) return;
            if(restarting==REQUEST_SETUP) {
                if(main_enter_setup_now()) {
                    phase=INACTIVE; restarting=0;
                    status.function_status&=~(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS);
                    main_update_ptt_status();
                }
            } else { phase=DONE; main_restart_now(); }
            return;
        }
        if(!computer_interface_is_active() && !expired(now,deadline) && (!bus_tx_idle() || rotator_stops_pending())) return;
        if(internal_comm_is_tx_queue_full()) return;
        if(internal_comm_add_tx_message(INT_COMM_PULL_THE_PLUG,0,0)) {
            led_set_error(LED_STATE_ON); phase=DONE;
        }
        break;
    default: break;
    }
}
