/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Foreground message dispatch. Validate payloads before touching application state.
 */
#include "amplifier_presets.h"
#include "event_handler.h"
#include "main.h"
#include "board.h"
#include "led_control.h"
#include "shutdown.h"
#include "band_ctrl.h"
#include "antenna_ctrl.h"
#include "radio_interface.h"
#include "sequencer.h"
#include "output_routes.h"
#include "interrupt_handler.h"
#include "errors.h"
#include "powermeter.h"
#include "display_handler.h"
#include "menu.h"
#include "ethernet.h"
#include "remote_control.h"
#include "computer_interface.h"
#include "../internal_comm.h"
#include "../event_queue.h"
#include "../wmv_bus/bus_ping.h"
#include "../remote_commands.h"
#ifdef OPENASC_GATEWAY
#include "gateway_port.h"
#include "bus_scan.h"
#endif

static uint8_t ascii_destination, rotating, rotator_errors;
static uint16_t rotator_targets[4];
static uint8_t amp_status_active,amp_remote_owner;
static uint32_t amp_last_status;

static void release_amp_request(void)
{
    if(!amp_remote_owner) return;
    amp_remote_owner=0;
    sequencer_remote_ptt(0);
}
static void refresh_amplifier(void)
{
    main_update_status_field();
    if(display_handler_get_view()==DISPLAY_HANDLER_VIEW_MENU && menu_curr_pos()==MENU_POS_AMP_STATUS)
        display_handler_repaint();
}
uint8_t event_amplifier_status_fresh(void)
{
    return amp_status_active &&
        (uint32_t)(event_queue_time()-amp_last_status)<4UL*BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
}
static void check_amplifier_timeout(void)
{
    /* A healthy WMV master can keep sending SYNC after the amplifier has
     * disappeared. Use only its own regular status, never an unrelated ping. */
    if(!amp_status_active) return;
    if(event_amplifier_status_fresh()) return;
    amp_status_active=0;
    if(main_get_amp_ctrl_enabled() && (amplifier_mode_pending() ||
       ((status.amp_flags&(1u<<AMP_STATUS_MAINS)) && (status.amp_flags&(1u<<AMP_STATUS_OPR_STBY))))) {
        status.amp_op_status=AMP_OP_STATUS_ERROR;
        main_update_ptt_status();
        refresh_amplifier();
    }
    release_amp_request();
}
unsigned char event_check_critical_cmd_list(void)
{ return bus_check_critical_cmd_state() || internal_comm_check_critical_cmd_state(); }

void event_check_pings(void)
{
    bus_struct_ping_status peer;
    check_amplifier_timeout();
    if(bus_ping_capacity_exceeded()) error_handler_set(ERROR_TYPE_BUS_RX_QUEUE_FULL,1,0);
    if (!bus_ping_get_failed_count()) return;
    peer=bus_ping_get_failed_ping();
    main_update_mainbox_list(peer.addr);
#ifdef WMV_UPDATE_PROTOTYPE
    /* A planned absence may exceed 30 seconds. The session itself holds
     * PTT locked. Preserve existing faults and all other peer timeouts. */
    if(panel_target_held(peer.addr) && (peer.device_type==DEVICE_ID_DRIVER_POS ||
       peer.device_type==DEVICE_ID_DRIVER_NEG || peer.device_type==DEVICE_ID_GENERAL_IO)) return;
#endif
    if (peer.device_type==DEVICE_ID_DRIVER_POS || peer.device_type==DEVICE_ID_DRIVER_NEG ||
        peer.device_type==DEVICE_ID_GENERAL_IO) {
        if (antenna_ctrl_check_address_in_use(peer.addr)) error_handler_set(ERROR_TYPE_ANT_PING_TIMEOUT,1,peer.addr);
        if (band_ctrl_check_address_in_use(peer.addr)) error_handler_set(ERROR_TYPE_BAND_PING_TIMEOUT,1,peer.addr);
    }
}
void event_internal_comm_parse_message(struct_comm_interface_msg message)
{
    if (message.length>UC_MESSAGE_DATA_SIZE) return;
    if(computer_interface_is_active() && message.cmd!=INT_COMM_TURN_DEVICE_OFF) return;
#ifdef OPENASC_GATEWAY
    if(gateway_locked() && message.cmd!=INT_COMM_TURN_DEVICE_OFF) return;
#endif
    switch (message.cmd) {
    case INT_COMM_TURN_DEVICE_OFF:
        if (!message.length) shutdown_request();
        break;
    case INT_COMM_PS2_KEYPRESSED:
        if (message.length==1) event_handler_process_ps2(message.data[0]);
        break;
    case INT_COMM_GET_BAND_BCD_STATUS:
        if (message.length==1) {
            uint8_t raw=(uint8_t)message.data[0];
            /* Yaesu BCD 0xA denotes 50 MHz, not our appended 60 m bus ID.
             * radio_get_current_band resolves ambiguous 40 m/zero codes
             * using fresh CAT. Keep this physical BCD observation intact. */
            radio_set_current_band(raw<=BAND_LEGACY_COUNT ? raw : raw==10 ? BAND_6M : BAND_UNDEFINED);
        }
        break;
    case INT_COMM_PC_CONNECT_TO_ADDR:
        if (message.length==1) ascii_destination=message.data[0];
        break;
    case INT_COMM_PC_SEND_TO_ADDR:
        if (ascii_destination && ascii_destination<255)
            bus_add_tx_message(bus_get_address(),ascii_destination,1u<<BUS_MESSAGE_FLAGS_NEED_ACK,
                               BUS_CMD_ASCII_DATA,message.length,(const uint8_t*)message.data);
        break;
    default: break;
    }
}
void event_reset_rotators(void)
{
    rotating=rotator_errors=0;
    led_set_rotation_active(LED_STATE_OFF);
    if (error_handler_get_state(ERROR_TYPE_ROTATOR_ERROR)) error_handler_clear(ERROR_TYPE_ROTATOR_ERROR);
}
uint16_t event_rotator_target(uint8_t index)
{
    if(index>=4 || !(rotating & (1u<<index)) || (rotator_errors & (1u<<index))) return UINT16_MAX;
    return rotator_targets[index];
}
static unsigned int word(const uint8_t *data) { return ((unsigned int)data[0]<<8)|data[1]; }
static uint16_t reported_target(const uint8_t *data,unsigned int heading)
{
    uint16_t target=word(data+4);
    uint8_t motion=data[6]&((1u<<FLAG_ROTATOR_ROTATION_CW)|(1u<<FLAG_ROTATOR_ROTATION_CCW)|(1u<<FLAG_ROTATOR_NO_ROTATION));
    /* Manual turns report the current bearing in both fields. North is a
     * valid destination, so never use zero to mean "no target". */
    if(data[0]!=DEVICE_ID_ROTATOR_UNIT || heading>360 || target>360 ||
       (motion!=(1u<<FLAG_ROTATOR_ROTATION_CW) && motion!=(1u<<FLAG_ROTATOR_ROTATION_CCW))) return UINT16_MAX;
    if(target==360) target=0;
    return target==(heading==360 ? 0 : heading) ? UINT16_MAX : target;
}
static uint8_t rotator_matches(uint8_t index,uint8_t address,uint8_t subaddress)
{ return antenna_ctrl_get_rotator_addr(index)==address && antenna_ctrl_get_rotator_sub_addr(index)==subaddress; }
void event_bus_parse_message(BUS_MESSAGE message)
{
    uint8_t i;
    const uint8_t *data=message.data;
    if (!message.from_addr || message.from_addr==255 || message.length>BUS_MESSAGE_DATA_SIZE) return;
#ifdef OPENASC_GATEWAY
    if(gateway_receive(&message)) return;
#endif
    switch (message.cmd) {
    case BUS_CMD_PING:
        if (!message.length) return;
        /* Legacy front panels send all four status bytes. A truncated update
         * must not replace a known band's ownership with zero-filled data. */
        if(data[0]==DEVICE_ID_MAINBOX && (message.length<5 || data[2]>BAND_MAX)) return;
#ifdef OPENASC_GATEWAY
        scan_observe(&message);
#endif
        bus_ping_new_stamp(message.from_addr,data[0],message.length-1,message.data+1);
        if(data[0]==DEVICE_ID_DRIVER_POS || data[0]==DEVICE_ID_DRIVER_NEG) {
            output_routes_discovered(message.from_addr);
            main_update_critical_list();
        }
        main_update_mainbox_list(message.from_addr);
        break;
    case BUS_CMD_SHUTTING_DOWN:
        if (message.length) return;
        bus_ping_clear_device(message.from_addr);
        main_update_mainbox_list(message.from_addr);
        break;
    case BUS_CMD_ROTATOR_STATUS_UPDATE:
        if (message.length<7) return;
        for (i=0;i<4;++i) if (rotator_matches(i,message.from_addr,data[1])) {
            unsigned int heading=word(data+2);
            uint8_t changed=antenna_ctrl_get_direction(i)!=heading || antenna_ctrl_get_rotator_flags(i)!=data[6];
            rotator_targets[i]=reported_target(data,heading);
            antenna_ctrl_set_rotator_flags(i,data[6]);
            antenna_ctrl_set_direction(heading,i);
            if (changed && display_handler_get_view()==DISPLAY_HANDLER_VIEW_ANTENNAS) display_handler_repaint();
            if (ethernet_is_active()) {
                uint8_t reply[4]={i,heading>>8,heading&255u,data[6]};
                ethernet_send_data(ETHERNET_BROADCAST_SOCKET,REMOTE_COMMAND_ROTATOR_SET_HEADING,4,reply);
            }
            if (data[6]&((1u<<FLAG_ROTATOR_ROTATION_CCW)|(1u<<FLAG_ROTATOR_ROTATION_CW))) rotating|=1u<<i;
            else rotating&=~(1u<<i);
        }
        led_set_rotation_active(rotating ? LED_STATE_ON : LED_STATE_OFF);
        break;
    case BUS_CMD_ROTATOR_ERROR:
        if (message.length<3) return;
        for (i=0;i<4;++i) if (rotator_matches(i,message.from_addr,data[0])) {
            if (data[1]) { rotator_errors|=1u<<i; rotator_targets[i]=UINT16_MAX; }
            else rotator_errors&=~(1u<<i);
            /* One recovered rotator must not clear a different rotator's fault. */
            if (rotator_errors) error_handler_set(ERROR_TYPE_ROTATOR_ERROR,1,data[2]);
            else error_handler_clear(ERROR_TYPE_ROTATOR_ERROR);
        }
        break;
    case BUS_CMD_POWERMETER_STATUS:
        if (runtime_settings.powermeter_address==message.from_addr ||
            (!runtime_settings.powermeter_address && status.selected_band>=1 && status.selected_band<=BAND_MAX &&
             main_get_powermeter_address(status.selected_band-1)==message.from_addr)) {
            MeterReport report;
            if(meter_decode_report(message.data,message.length,&report)) powermeter_update_report(&report);
        }
        break;
    case BUS_CMD_ASCII_DATA:
        if (ethernet_is_active()) remote_control_forward_terminal(message.from_addr,message.length,message.data);
        else internal_comm_add_tx_message(INT_COMM_PC_SEND_TO_ADDR,message.length,(char*)message.data);
        break;
    case BUS_CMD_AMPLIFIER_GET_STATUS:
        if(message.length<5 || message.length>7 || main_get_amp_addr()!=message.from_addr ||
           main_get_amp_sub_addr()!=data[0]) return;
        if(message.length==7) {
#ifdef WMV_TRANSACTIONS
            /* The reply's own flags number traffic in the other direction.
             * Drop stale confirmations before refreshing status or its timer. */
            if(!message.to_addr || message.to_addr!=bus_get_address() ||
               !(message.flags&WMV_ACK_REQUEST) || !(message.flags&WMV_SEQUENCE_MASK) ||
               !data[6] || (data[6]&WMV_ACK_REQUEST) || bus_tx_request_unsent(message.from_addr,data[6]) ||
               !amplifier_mode_confirmation(data[6],data[1],data[2])) return;
#else
            return;
#endif
        }
        amp_last_status=event_queue_time();
        amp_status_active=1;
        i=status.amp_flags!=data[1] || status.amp_op_status!=data[2] || status.amp_band!=data[3] ||
            status.amp_segment!=data[4] || status.amp_antenna_known!=(message.length>=6) ||
            status.amp_antenna_comb!=(message.length>=6 ? data[5] : 0);
        status.amp_flags=data[1]; status.amp_op_status=data[2]; status.amp_band=data[3]; status.amp_segment=data[4];
        status.amp_antenna_known=message.length>=6;
        status.amp_antenna_comb=status.amp_antenna_known ? data[5] : 0;
        /* A mode confirmation cannot complete a separate preset request. */
        if(message.length!=7) amplifier_presets_status_received();
        main_update_ptt_status();
        if(!(status.amp_flags&(1u<<AMP_STATUS_MAINS))) release_amp_request();
        if(i) refresh_amplifier();
        break;
    case BUS_CMD_AMPLIFIER_ERROR:
        if (message.length && main_get_amp_addr()==message.from_addr && main_get_amp_sub_addr()==data[0])
            error_handler_set(ERROR_TYPE_PA_ERROR,1,0);
        break;
    case BUS_CMD_SET_PTT_STATUS:
        /* There is one shared remote input. A second sender cannot key over
         * an amplifier press, cancel it, or defeat its status timeout. */
        if(!message.to_addr || message.to_addr!=bus_get_address() ||
           message.length!=2 || data[1]>1) return;
        if(amp_remote_owner && message.from_addr!=amp_remote_owner) return;
        if(!data[1]) {
            /* The owner must still be able to release during setup/shutdown. */
            amp_remote_owner=0;
            sequencer_remote_ptt(0);
            return;
        }
        if(computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) return;
        if(main_get_amp_ctrl_enabled() && message.from_addr==main_get_amp_addr()) {
            /* A delayed press cannot renew an expired status. */
            check_amplifier_timeout();
            if(!amp_status_active || !(status.amp_flags&(1u<<AMP_STATUS_MAINS))) return;
            amp_remote_owner=message.from_addr;
        }
        sequencer_remote_ptt(1);
        break;
    default: break; /* ACK/NACK belong to the transport, not the application. */
    }
}
void event_check_ptt_inputs(void)
{
    status.ext_devices_current_state=ih_poll_ext_devices();
    status.ext_devices_last_state=status.ext_devices_current_state;
    event_parse_ext_event((1u<<STATUS_FOOTSWITCH_BIT)|(1u<<STATUS_USB2_RTS_BIT));
}
void event_parse_ext_event(unsigned int changed)
{
    uint8_t sense=sequencer_get_radio_sense() ? STATUS_RADIO_SENSE2_BIT : STATUS_RADIO_SENSE1_BIT;
    clear_screensaver_timer();
    if (changed&(1u<<STATUS_FOOTSWITCH_BIT)) {
        if (status.ext_devices_current_state&(1u<<STATUS_FOOTSWITCH_BIT)) sequencer_footsw_released();
        else sequencer_footsw_pressed();
    }
    if (changed&(1u<<STATUS_USB2_RTS_BIT)) {
        uint8_t level=!!(status.ext_devices_current_state&(1u<<STATUS_USB2_RTS_BIT));
        if (level!=sequencer_get_rts_polarity()) sequencer_computer_rts_activated();
        else sequencer_computer_rts_deactivated();
    }
    if (changed&(1u<<sense)) {
        uint8_t level=!!(status.ext_devices_current_state&(1u<<sense));
        if (level==sequencer_get_sense_polarity()) sequencer_radio_sense_activated();
        else sequencer_radio_sense_deactivated();
    }
}
