/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Local buttons, keypad and remote actions share the same bounded handlers.
 */
#include "amplifier_presets.h"
#include <avr/pgmspace.h>
#include "event_handler.h"
#include "main.h"
#include "board.h"
#include "runtime.h"
#include "interrupt_handler.h"
#include "antenna_ctrl.h"
#include "band_ctrl.h"
#include "radio_interface.h"
#include "sub_menu.h"
#include "led_control.h"
#include "menu.h"
#include "display_handler.h"
#include "computer_interface.h"
#include "shutdown.h"
#include "rotary_encoder.h"
#include "../event_queue.h"
extern unsigned int main_flags;
static struct { uint8_t address, sub_address; } aux_rotator[2];
static uint8_t aux_release_pending;
static uint8_t band_selected(void)
{
    return status.selected_band>=1 && status.selected_band<=BAND_MAX;
}
void event_handler_process_ps2(unsigned char code)
{
    static const uint8_t keys[21] PROGMEM={
        KEYPAD_BTN_0,KEYPAD_BTN_1,KEYPAD_BTN_2,KEYPAD_BTN_3,KEYPAD_BTN_4,
        KEYPAD_BTN_5,KEYPAD_BTN_6,KEYPAD_BTN_7,KEYPAD_BTN_8,KEYPAD_BTN_9,
        KEYPAD_BTN_A,KEYPAD_BTN_B,KEYPAD_BTN_C,KEYPAD_BTN_D,KEYPAD_BTN_E,
        KEYPAD_BTN_F,KEYPAD_BTN_G,KEYPAD_BTN_E1,KEYPAD_BTN_E2,KEYPAD_BTN_E3,KEYPAD_BTN_E4
    };
    uint8_t i;
    for(i=0;i<sizeof keys;++i) if(pgm_read_byte(keys+i)==code) {
        event_process_task(ext_key_get_assignment(i)); return;
    }
}
static void amp_command(uint8_t command,uint8_t band,uint8_t segment,uint8_t antenna)
{
    uint8_t address=main_get_amp_addr(),sequence;
    uint8_t data[4]={0,band,segment,antenna};
    if(!main_get_amp_ctrl_enabled() || !address || radio_get_ptt_status()) return;
    data[0]=main_get_amp_sub_addr();
    if(command==BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS) {
        if(bus_add_tx_message_tracked(bus_get_address(),address,WMV_ACK_REQUEST,command,1,data,&sequence)==WMV_OK)
            amplifier_mode_requested(sequence);
        return;
    }
    if(bus_add_tx_message(bus_get_address(),address,WMV_ACK_REQUEST,command,
                       command==BUS_CMD_AMPLIFIER_TUNE ? 4 : 1,data)!=WMV_OK) return;
    if(command==BUS_CMD_AMPLIFIER_TUNE) amplifier_presets_manual_recall(segment);
}
void event_process_task(unsigned char task)
{
    if((computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) && task!=EXT_CTRL_ROTATE_STOP) return;
    clear_screensaver_timer();
    if(task>=EXT_CTRL_SELECT_SEGMENT_1 && task<=EXT_CTRL_SELECT_SEGMENT_6) {
        band_ctrl_select_segment(task-EXT_CTRL_SELECT_SEGMENT_1+1u,1); return;
    }
    if(task>=EXT_CTRL_SEL_RX_ANT1 && task<=EXT_CTRL_SEL_RX_ANT12) { event_set_rx_antenna(task); return; }
    if(task>=EXT_CTRL_SET_ARRAY_DIR1 && task<=EXT_CTRL_SET_ARRAY_DIR8) {
        sub_menu_set_array_dir(task-EXT_CTRL_SET_ARRAY_DIR1); display_handler_repaint(); return;
    }
    if(task>=EXT_CTRL_SET_STACK_COMB1 && task<=EXT_CTRL_SET_STACK_COMB6) {
        sub_menu_set_stack_comb(task-EXT_CTRL_SET_STACK_COMB1); display_handler_repaint(); return;
    }
    if(task>=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1 && task<=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6) {
        if(!band_selected() || main_get_current_band()>BAND_LEGACY_COUNT) return; /* Installed amplifiers have nine band slots. */
        uint8_t segment=task-EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1;
        if(segment>=main_get_settings_ptr()->amp_band_seg_count) return;
        amp_command(BUS_CMD_AMPLIFIER_TUNE,main_get_current_band(),segment,amplifier_preset_antenna()); return;
    }
    switch(task) {
    case EXT_CTRL_TOGGLE_TX_ANT1: event_tx_button1_pressed(); break;
    case EXT_CTRL_TOGGLE_TX_ANT2: event_tx_button2_pressed(); break;
    case EXT_CTRL_TOGGLE_TX_ANT3: event_tx_button3_pressed(); break;
    case EXT_CTRL_TOGGLE_TX_ANT4: event_tx_button4_pressed(); break;
    case EXT_CTRL_TOGGLE_RX_ANT1: event_rx_button1_pressed(); break;
    case EXT_CTRL_TOGGLE_RX_ANT2: event_rx_button2_pressed(); break;
    case EXT_CTRL_TOGGLE_RX_ANT3: event_rx_button3_pressed(); break;
    case EXT_CTRL_TOGGLE_RX_ANT4: event_rx_button4_pressed(); break;
    case EXT_CTRL_TOGGLE_TXRX_MODE: event_txrx_mode_pressed(); break;
    case EXT_CTRL_TOGGLE_RX_ANT_MODE: event_rxant_button_pressed(); break;
    case EXT_CTRL_ROTATE_CW: antenna_ctrl_rotate_cw(); break;
    case EXT_CTRL_ROTATE_CCW: antenna_ctrl_rotate_ccw(); break;
    case EXT_CTRL_ROTATE_STOP: antenna_ctrl_rotate_stop(); break;
    case EXT_CTRL_SEL_RX_NONE: event_set_rx_antenna(0); break;
    case EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF: amp_command(BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,0,0,0); break;
    case EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY: amp_command(BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,0,0,0); break;
    case EXT_CTRL_AMPLIFIER_RESET: amp_command(BUS_CMD_AMPLIFIER_RESET,0,0,0); break;
    /* Retain the legacy assignment value, but require an explicit segment. */
    case EXT_CTRL_AMPLIFIER_TUNE: break;
    case EXT_CTRL_TOGGLE_ROTATE_BUTTON: event_rotate_button_pressed(); break;
    case EXT_CTRL_TOGGLE_SUBMENU_BUTTON: event_sub_button_pressed(); break;
    case EXT_CTRL_TOGGLE_MENU_BUTTON: event_menu_button_pressed(); break;
    case EXT_CTRL_TOGGLE_KNOB_ROTATE_CW: event_pulse_sensor_up(); break;
    case EXT_CTRL_TOGGLE_KNOB_ROTATE_CCW: event_pulse_sensor_down(); break;
    case EXT_CTRL_TOGGLE_KNOB_BUTTON: event_pulse_button_pressed(); break;
    case EXT_CTRL_CHANGE_BAND_UP:
        if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL && status.selected_band<BAND_MAX)
            main_set_new_band(status.selected_band+1u);
        break;
    case EXT_CTRL_CHANGE_BAND_DOWN:
        if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL && status.selected_band)
            main_set_new_band(status.selected_band-1u);
        break;
    case EXT_CTRL_SEL_BAND_PORTION:
        band_ctrl_select_segment(status.current_band_portion>=band_ctrl_segment_count() ? BAND_LOW : status.current_band_portion+1u,0);
        break;
    case EXT_CTRL_SEGMENT_PREVIOUS: band_ctrl_step_segment(0); break;
    case EXT_CTRL_SEGMENT_NEXT: band_ctrl_step_segment(1); break;
    /* Segment-selection-only commands were never implemented in the original.
     * Keep them inactive until an amplifier defines that command behavior. */
    default: break;
    }
}
static void knob(uint8_t up)
{
    clear_screensaver_timer();
    if(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) { menu_action(up ? MENU_SCROLL_UP : MENU_SCROLL_DOWN); return; }
    switch(status.knob_function) {
    case KNOB_FUNCTION_RX_ANT:
        if(status.function_status&(1u<<FUNC_STATUS_RXANT)) {
            uint8_t next=antenna_ctrl_next_rx(status.selected_rx_antenna,up);
            if(next==status.selected_rx_antenna) break;
            status.selected_rx_antenna=next;
            status.last_rx_antenna=status.selected_rx_antenna;
            runtime.counter_last_pulse_event=0;
            main_flags&=~(1u<<FLAG_PROCESS_RX_ANT_CHANGE);
            main_flags|=1u<<FLAG_CHANGE_RX_ANT;
            main_update_critical_list(); display_handler_repaint();
        }
        break;
    case KNOB_FUNCTION_SELECT_BAND:
        if(up && status.new_band) --status.new_band;
        if(!up && status.new_band<BAND_MAX) ++status.new_band;
        break;
    case KNOB_FUNCTION_SET_HEADING:
        if(!band_selected()) break;
        if(!(status.function_status&(1u<<FUNC_STATUS_SELECT_ANT_ROTATE)) && status.antenna_to_rotate>=1 && status.antenna_to_rotate<=4) {
            uint8_t index=status.antenna_to_rotate-1u;
            uint32_t low=antenna_ctrl_get_start_heading(index), high=low+antenna_ctrl_get_max_rotation(index);
            uint32_t value=status.new_beamheading,step=status.rotator_step_resolution ? status.rotator_step_resolution : 1;
            if(high>UINT16_MAX) high=UINT16_MAX;
            if(value<low || value>high) value=low;
            if(up) value=value+step>high ? low : value+step;
            else value=value<low+step ? high : value-step;
            status.new_beamheading=(uint16_t)value; display_handler_repaint();
        }
        break;
    case KNOB_FUNCTION_SET_SUBMENU:
        if(!band_selected()) break;
        if(!radio_get_ptt_status() && (status.function_status&(1u<<FUNC_STATUS_SUBMENU))) {
            uint8_t previous=sub_menu_get_current_pos(status.sub_menu_antenna_index);
            if(up) sub_menu_pos_up(status.sub_menu_antenna_index); else sub_menu_pos_down(status.sub_menu_antenna_index);
            if(previous==sub_menu_get_current_pos(status.sub_menu_antenna_index)) break;
            /* Only a changed deferred choice restarts its delay. Scrolling a
             * menu or editing a heading must not keep PTT inhibited forever. */
            runtime.counter_last_pulse_event=0;
            main_flags&=~(1u<<FLAG_PROCESS_SUBMENU_CHANGE);
            main_flags|=1u<<FLAG_CHANGE_SUBMENU;
            main_update_critical_list(); display_handler_repaint();
        }
        break;
    default: break;
    }
}
void event_pulse_sensor_up(void) { knob(1); }
void event_pulse_sensor_down(void) { knob(0); }
void event_poll_inputs(void)
{
    uint8_t remaining=rotary_encoder_pending();
    uint8_t stopped=computer_interface_is_active() ||
        (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS));
    /* Apply all steps captured before this pass, in order, then repaint once.
     * One step per main-loop pass lets fast turns build seconds of UI lag.
     * A fixed snapshot also prevents continuous input starving other services. */
    while(remaining--) {
        int movement=rotary_encoder_poll();
        if(stopped) continue;
        if(movement>0) knob(1);
        else if(movement<0) knob(0);
    }
    if(stopped) return;
    /* A press must commit the edited value after pending movement, rather than
     * accepting an old heading and replaying its steps in a different view. */
    if(main_flags&(1u<<FLAG_POLL_BUTTONS)) {
        main_flags&=~(1u<<FLAG_POLL_BUTTONS);
        event_poll_buttons();
    }
}
void event_rotate_button_pressed(void)
{
    uint8_t i,mask=antenna_ctrl_get_rotatable(),count=0,index=0;
    clear_screensaver_timer();
    if(!band_selected()) return;
    if((status.function_status&(1u<<FUNC_STATUS_ROTATE)) && status.knob_function==KNOB_FUNCTION_SET_HEADING) {
        status.function_status&=~((1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE));
        status.antenna_to_rotate=0; led_set_rotate(LED_STATE_OFF); set_tx_ant_leds();
        set_knob_function(KNOB_FUNCTION_AUTO); display_handler_prev_view(); return;
    }
    for(i=0;i<4;++i) if(mask&(1u<<i)) { ++count; index=i; }
    if(!count) return;
    status.function_status|=1u<<FUNC_STATUS_ROTATE; led_set_rotate(LED_STATE_ON);
    set_knob_function(KNOB_FUNCTION_SET_HEADING);
    if(count==1) {
        status.function_status&=~(1u<<FUNC_STATUS_SELECT_ANT_ROTATE);
        status.antenna_to_rotate=index+1u; antenna_ctrl_set_antenna_to_rotate(index);
        status.new_beamheading=antenna_ctrl_get_direction(index);
        display_handler_new_view(DISPLAY_HANDLER_VIEW_SET_ROTATOR_DIR);
    } else {
        status.antenna_to_rotate=0; status.function_status|=1u<<FUNC_STATUS_SELECT_ANT_ROTATE;
        display_handler_repaint();
    }
}
void event_poll_buttons(void)
{
    /* Four consecutive 10 ms samples per bit; one bouncing button does not
     * delay an unrelated press. Keep external PTT inputs free of this delay. */
    static uint16_t counter0=UINT16_MAX,counter1=UINT16_MAX;
    static uint8_t setup_hold;
    static uint32_t setup_started;
    const uint16_t setup_buttons=(1u<<FLAG_BUTTON_ROTATE_BIT)|(1u<<FLAG_BUTTON_SUBMENU_BIT);
    uint16_t raw=(uint16_t)ih_poll_buttons(), changed=raw^status.buttons_last_state,pressed;
    counter0=~(counter0&changed); counter1=counter0^(counter1&changed);
    changed&=counter0&counter1;
    status.buttons_current_state=status.buttons_last_state^changed;
    pressed=changed&status.buttons_current_state;
    if((status.buttons_current_state&setup_buttons)==setup_buttons &&
       !(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) {
        if(!setup_hold) { setup_hold=1; setup_started=event_queue_time(); clear_screensaver_timer(); }
        if((uint32_t)(event_queue_time()-setup_started)>=3000u) setup_request();
        pressed=0; /* The chord does not activate either button or another action. */
    } else setup_hold=0;
    if(pressed&(1u<<FLAG_BUTTON1_TX_BIT)) event_tx_button1_pressed();
    if(pressed&(1u<<FLAG_BUTTON2_TX_BIT)) event_tx_button2_pressed();
    if(pressed&(1u<<FLAG_BUTTON3_TX_BIT)) event_tx_button3_pressed();
    if(pressed&(1u<<FLAG_BUTTON4_TX_BIT)) event_tx_button4_pressed();
    if(pressed&(1u<<FLAG_BUTTON1_RX_BIT)) event_rx_button1_pressed();
    if(pressed&(1u<<FLAG_BUTTON2_RX_BIT)) event_rx_button2_pressed();
    if(pressed&(1u<<FLAG_BUTTON3_RX_BIT)) event_rx_button3_pressed();
    if(pressed&(1u<<FLAG_BUTTON4_RX_BIT)) event_rx_button4_pressed();
    if(pressed&(1u<<FLAG_BUTTON_TXRX_BIT)) event_txrx_mode_pressed();
    if(pressed&(1u<<FLAG_BUTTON_ROTATE_BIT)) event_rotate_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_RXANT_BIT)) event_rxant_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_SUBMENU_BIT)) event_sub_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_MENU_BIT)) event_menu_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_PULSE_BIT)) event_pulse_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_AUX1_BIT)) event_aux1_button_pressed();
    if(pressed&(1u<<FLAG_BUTTON_AUX2_BIT)) event_aux2_button_pressed();
    if(changed&~pressed&(1u<<FLAG_BUTTON_AUX1_BIT)) event_aux1_button_released();
    if(changed&~pressed&(1u<<FLAG_BUTTON_AUX2_BIT)) event_aux2_button_released();
    status.buttons_last_state=status.buttons_current_state;
}

void event_pulse_button_pressed(void) {
  clear_screensaver_timer();
  
  if (status.function_status & (1<<FUNC_STATUS_MENU_ACTIVE))
    menu_action(MENU_BUTTON_PRESSED);
  else if (status.knob_function == KNOB_FUNCTION_SELECT_BAND) {
    main_set_new_band(status.new_band);
  }
  else if (status.knob_function == KNOB_FUNCTION_SET_HEADING) {
    if(!band_selected()) return;
    if (status.antenna_to_rotate != 0) {
      if(!antenna_ctrl_rotate(status.antenna_to_rotate-1,status.new_beamheading)) return;
    
      led_set_rotate(LED_STATE_OFF);
      status.function_status &= ~(1<<FUNC_STATUS_ROTATE);

      status.function_status &= ~(1<<FUNC_STATUS_SELECT_ANT_ROTATE);
      status.antenna_to_rotate = 0;

      set_knob_function(KNOB_FUNCTION_AUTO);
    
      display_handler_prev_view();
    }
  }
  else if (status.knob_function == KNOB_FUNCTION_SET_SUBMENU) {
    clear_screensaver_timer();
    
    //If we press the rotary knob while selecting sub menu we exit the sub menu. This
    //is so that the function is equal to other functions of the device
    led_set_submenu(LED_STATE_OFF);
    status.function_status &= ~(1<<FUNC_STATUS_SUBMENU);
    set_knob_function(KNOB_FUNCTION_AUTO);

    display_handler_prev_view();        
  }
}

void event_menu_button_pressed(void) {
  clear_screensaver_timer();  
  
  if (status.function_status & (1<<FUNC_STATUS_MENU_ACTIVE)) {
    status.function_status &= ~(1<<FUNC_STATUS_MENU_ACTIVE);
    led_set_menu(LED_STATE_OFF);
    display_handler_prev_view();
  }
  else {
    menu_reset();

    //If the ERROR led is lit and we push the menu button we automatically end up at the ERROR menu view
    if (led_get_status() & (1u<<LED_STATUS_ERROR))
      menu_set_pos(MENU_POS_SHOW_ERRORS);

    status.function_status |= (1<<FUNC_STATUS_MENU_ACTIVE);
    led_set_menu(LED_STATE_ON);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_MENU);
  }
}

void event_poll_ext_device(void) {
	status.ext_devices_current_state = ih_poll_ext_devices();
	
	if (status.ext_devices_current_state != status.ext_devices_last_state) {
		event_parse_ext_event(status.ext_devices_current_state ^ status.ext_devices_last_state);
	}

	status.ext_devices_last_state = status.ext_devices_current_state;
}

static void aux_pressed(uint8_t index)
{
    uint8_t task=main_get_aux_button(index+1u);
    if(aux_release_pending&(1u<<index)) return; /* Keep an older stop's destination. */
    aux_rotator[index].address=0;
    if(task==EXT_CTRL_ROTATE_CW || task==EXT_CTRL_ROTATE_CCW) {
        uint8_t antenna=antenna_ctrl_get_antenna_to_rotate();
        aux_rotator[index].address=antenna_ctrl_get_rotator_addr(antenna);
        aux_rotator[index].sub_address=antenna_ctrl_get_rotator_sub_addr(antenna);
    }
    event_process_task(task);
}
void event_poll_aux_releases(void)
{
    uint8_t i;
    for(i=0;i<2;++i) if((aux_release_pending&(1u<<i)) &&
        antenna_ctrl_rotate_stop_target(aux_rotator[i].address,aux_rotator[i].sub_address)) {
        aux_release_pending&=(uint8_t)~(1u<<i); aux_rotator[i].address=0;
    }
}
static void aux_released(uint8_t index)
{
    /* The selected antenna, band or button assignment may have changed since
     * the press. Stop the original physical destination, not the current one. */
    if(aux_rotator[index].address) {
        aux_release_pending|=1u<<index;
        event_poll_aux_releases();
    }
}
void event_aux1_button_pressed(void) { aux_pressed(0); }
void event_aux2_button_pressed(void) { aux_pressed(1); }
void event_aux1_button_released(void) { aux_released(0); }
void event_aux2_button_released(void) { aux_released(1); }

void event_sub_button_pressed(void) {
	clear_screensaver_timer();
	if(!band_selected()) return;
	
  if (sub_menu_get_count() != 0) {
    if ((status.function_status & (1<<FUNC_STATUS_SUBMENU)) == 0) {
      led_set_submenu(LED_STATE_ON);
      status.function_status |= (1<<FUNC_STATUS_SUBMENU);
      set_knob_function(KNOB_FUNCTION_SET_SUBMENU);
            
      for (unsigned char i=0;i<4;i++)
        if (sub_menu_get_combination_count(i)) { status.sub_menu_antenna_index=i; break; }
      display_handler_new_view(DISPLAY_HANDLER_VIEW_SUBMENU);
    }
    else if (status.knob_function != KNOB_FUNCTION_SET_SUBMENU) {
      set_knob_function(KNOB_FUNCTION_SET_SUBMENU);
    }
    else {
      led_set_submenu(LED_STATE_OFF);
      status.function_status &= ~(1<<FUNC_STATUS_SUBMENU);
      set_knob_function(KNOB_FUNCTION_AUTO);

      display_handler_prev_view();
    }
  }
  else {
    //Make sure that no sub menu stuff is used
    led_set_submenu(LED_STATE_OFF);
    status.function_status &= ~(1<<FUNC_STATUS_SUBMENU);
    set_knob_function(KNOB_FUNCTION_AUTO);
  }
}
