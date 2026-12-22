/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Application state and policy. Drivers and input handlers use this interface.
 */
#include "amplifier_presets.h"
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include "application.h"
#include "main.h"
#include "board.h"
#include "runtime.h"
#include "eeprom.h"
#include "computer_interface.h"
#include "event_handler.h"
#include "output_routes.h"
#include "shutdown.h"
#include "errors.h"
#include "display_handler.h"
#include "led_control.h"
#include "powermeter.h"
#include "frequency_display.h"
#include "cat_power.h"
#include "../event_queue.h"
#include "../wmv_bus/bus_ping.h"
struct_status status;
struct_runtime_settings runtime_settings;
unsigned int main_flags;
static struct_setting settings;
static uint16_t rejected_band_locks;
static uint8_t allow_band_followers;
static unsigned char txrx_enabled=1;
static unsigned char sk3w_buttons;
unsigned char main_get_txrx_enabled(void) { return txrx_enabled; }
unsigned char main_get_sk3w_buttons(void) { return sk3w_buttons; }

void clear_screensaver_timer(void) {
	runtime.counter_screensaver_timeout = 0;
	
	if (display_handler_screensaver_mode()) {
		display_handler_disable_screensaver();
		display_handler_set_backlight(runtime_settings.lcd_backlight_value);

    display_handler_repaint();
  }
}

unsigned char main_get_ethernet_local_mode(void) {
  return 0; /* Retained API; native clients no longer stream the LCD. */
}

struct_setting* main_get_settings_ptr(void) {
  return((struct_setting *)&settings);
}

void main_set_band_change_mode(unsigned char mode) {
  if(mode>BAND_CHANGE_MODE_AUTO) return;
  if(mode==BAND_CHANGE_MODE_MANUAL) band_ctrl_reset_radio_tracking();
  if(mode==runtime_settings.band_change_mode) return;
  runtime_settings.band_change_mode = mode;
  if(mode==BAND_CHANGE_MODE_AUTO) main_flags|=1u<<FLAG_POLL_RADIO;
  set_knob_function(KNOB_FUNCTION_AUTO);
  display_handler_repaint();
}

unsigned char main_get_default_band_change_mode(void) {
  return radio_interface_get_interface()==RADIO_INTERFACE_MANUAL ? BAND_CHANGE_MODE_MANUAL : BAND_CHANGE_MODE_AUTO;
}

unsigned char main_get_amp_func_flags(void) {
  return(settings.amp_func_conf);
}

unsigned char main_get_amp_sub_addr(void) {
  return(settings.amp_sub_addr);
}

unsigned char main_get_amp_addr(void) {
  return(settings.amp_addr);  
}

unsigned char main_get_amp_ctrl_enabled(void) {
  return(settings.amp_ctrl_enabled);
}

unsigned char main_get_current_band(void) {
	return(status.selected_band);
}

unsigned char main_get_status_field_index(void) {
  return(settings.status_field_index);
}

/* Only a band that passed the ordinary entry check can be selected. A peer
 * reporting that same band afterwards is a follower. All cross-band locks
 * and every new entry still use the configured mask. */
static uint16_t active_band_locks(uint16_t locks) {
  if(allow_band_followers && status.selected_band && status.selected_band<=BAND_MAX)
    locks &= ~((uint16_t)1u << (status.selected_band-1u));
  return locks;
}

static void check_band_conflict(void) {
  uint8_t peer=0;
  if(status.selected_band && status.selected_band<=BAND_MAX)
    peer=bus_ping_band_conflict(bus_get_address(),active_band_locks(band_ctrl_get_lock_conf()));
  if(!peer && rejected_band_locks)
    peer=bus_ping_band_conflict(bus_get_address(),rejected_band_locks);
  if(peer) error_handler_set(ERROR_TYPE_BAND_IN_USE,1,peer);
  else {
    rejected_band_locks=0;
    if(error_handler_get_state(ERROR_TYPE_BAND_IN_USE)) error_handler_clear(ERROR_TYPE_BAND_IN_USE);
  }
}

static unsigned char change_band(unsigned char band,unsigned char restore_mode) {
  if (band > BAND_MAX || computer_interface_is_active() || radio_get_ptt_status() || (status.function_status & (1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) return 0;
  if(!band && restore_mode) {
    band_ctrl_clear_segment_override();
    main_set_band_change_mode(main_get_default_band_change_mode());
  }
  status.new_band = band;
  /* Selecting the active band only cancels a preview. Reloading it would
   * discard antenna/editor choices and reset the high/low portion. */
  if (band != status.selected_band) {
    status.current_band_portion = BAND_LOW;
    band_ctrl_change_band(band);
    send_ping();
  }
  if(status.selected_band!=band) return 0;
  rejected_band_locks=0;
  check_band_conflict();
  return 1;
}

unsigned char main_set_new_band(unsigned char band) { return change_band(band,1); }
unsigned char main_release_band(void) { return change_band(BAND_UNDEFINED,0); }

void main_report_band_conflict(unsigned char band) {
  rejected_band_locks=0;
  if(band && band<=BAND_MAX) {
    uint16_t locks=eeprom_get_band_lock_conf(band);
    if(band==status.selected_band) locks=active_band_locks(locks);
    if(eeprom_is_healthy() && bus_ping_band_conflict(bus_get_address(),locks))
      rejected_band_locks=locks;
  }
  check_band_conflict();
}

void event_add_message(void (*func)(void), unsigned int offset, unsigned char id) {
    EVENT_MESSAGE event = {func, event_queue_time() + offset, id};
    event_queue_add(event);
}

unsigned char main_get_powermeter_address(unsigned char band) {
	return band < BAND_MAX ? settings.powermeter_address[band] : 0;
}

unsigned char ext_key_get_assignment(unsigned char index) {
  return index < sizeof settings.ext_key_assignments ? settings.ext_key_assignments[index] : 0;
}

unsigned char main_band_change_ok(unsigned char band) {
    unsigned int lock_conf;
    if (band > BAND_MAX) return 0;
    if (!band) return 1;
    /* A permission check must not replace the live antenna/submenu settings. */
    lock_conf=eeprom_get_band_lock_conf(band);
    if (!eeprom_is_healthy() || bus_ping_capacity_exceeded()) return 0;
    if(band==status.selected_band) lock_conf=active_band_locks(lock_conf);
    return !bus_ping_band_conflict(bus_get_address(),lock_conf);
}

unsigned char main_get_aux_button(unsigned char buttonIndex) {
	if (buttonIndex == 1)
		return(settings.aux1_button_func);
	else if (buttonIndex == 2)
		return(settings.aux2_button_func);
	
	return(0);
}

void ext_key_set_assignment(unsigned char index, unsigned char func) {
	if (index < sizeof settings.ext_key_assignments) settings.ext_key_assignments[index] = func;
}

void main_process_lock(unsigned char lock_status) {
  if (lock_status == 1) {
    sequencer_lock_all();
    
    main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND);
    
    if (status.alarm_output == 0) {
      PORTB |= (1<<ALARM_OUTPUT_BIT);
      status.alarm_output = 1;
    }    
    
    led_set_ptt(LED_STATE_PTT_INHIBIT); 
  }
}

void shutdown_device(void) {
    shutdown_request();
}

void set_tx_ant_leds(void) {
	for (unsigned char i=0;i<4;i++)
		if (status.selected_ant & (1<<i))
			led_set_tx_ant(i+1,LED_STATE_ON);
	else
		led_set_tx_ant(i+1,LED_STATE_OFF);
}

void set_knob_function(unsigned char function) {
    if (function == KNOB_FUNCTION_AUTO) {
        if ((status.function_status & (1u<<FUNC_STATUS_SUBMENU)) &&
            status.sub_menu_antenna_index < 4 && sub_menu_get_combination_count(status.sub_menu_antenna_index))
            function = KNOB_FUNCTION_SET_SUBMENU;
        else if ((status.function_status & (1u<<FUNC_STATUS_ROTATE)) &&
                 ((status.function_status & (1u<<FUNC_STATUS_SELECT_ANT_ROTATE)) ||
                  (status.antenna_to_rotate >= 1 && status.antenna_to_rotate <= 4)))
            function = KNOB_FUNCTION_SET_HEADING;
        else if ((status.function_status & (1u<<FUNC_STATUS_RXANT)) && antenna_ctrl_get_rx_antenna_count())
            function = KNOB_FUNCTION_RX_ANT;
        else function = runtime_settings.band_change_mode == BAND_CHANGE_MODE_MANUAL ? KNOB_FUNCTION_SELECT_BAND : KNOB_FUNCTION_NONE;
    }
    /* A suspended rotator chooser must release the TX indicators as well as
     * the buttons. AUTO may resume it later, with its blink handled by runtime. */
    if(status.knob_function==KNOB_FUNCTION_SET_HEADING && function!=KNOB_FUNCTION_SET_HEADING &&
       (status.function_status&(1u<<FUNC_STATUS_SELECT_ANT_ROTATE))) set_tx_ant_leds();
    status.knob_prev_function = status.knob_function;
    status.knob_function = function;
}

void main_save_settings(void) {
	eeprom_save_runtime_settings(&runtime_settings);
}

void main_update_critical_list(void) {
    static uint32_t tail_deadline;
    static uint8_t settling;
    uint8_t busy = event_check_critical_cmd_list() || output_routes_critical_busy() ||
        (main_flags & ((1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE)));
    if (busy) {
        status.curr_critical_cmd_state = 1;
        settling = 0;
    } else if (status.curr_critical_cmd_state) {
        if (!settling) { settling = 1; tail_deadline = event_queue_time() + CRITICAL_CMD_CHANGE_TAIL_TIME; }
        if ((int32_t)(event_queue_time() - tail_deadline) >= 0) {
            status.curr_critical_cmd_state = 0;
            settling = 0;
        }
    }
    if (status.last_critical_cmd_state != status.curr_critical_cmd_state) {
        status.last_critical_cmd_state = status.curr_critical_cmd_state;
        main_update_ptt_status();
    }
}

void main_update_ptt_status(void) {
    uint8_t state=0, i, mask=status.selected_ant&15u;
    if(!status.selected_band || status.selected_band>BAND_MAX || !mask || !antenna_ctrl_comb_allowed(mask) ||
       (!status.current_band_portion || status.current_band_portion>band_ctrl_segment_count())) state=1;
    else {
        if(mask&runtime_settings.antenna_disabled[status.selected_band-1u]) state=1;
        for(i=0;i<4;++i) if((mask&(1u<<i)) && !(antenna_ctrl_get_flags(i)&(1u<<ANTENNA_EXIST_FLAG))) state=1;
    }

  if (radio_get_ptt_status() != 0)
    state = 2;
  
#ifdef WMV_UPDATE_PROTOTYPE
    if (panel_held_driver()) state = 3;
#endif
    if (status.curr_critical_cmd_state != 0)
    state = 3;

  if (main_get_amp_ctrl_enabled()) {
    if ((status.amp_flags & (1<<AMP_STATUS_MAINS)) && (status.amp_flags & (1<<AMP_STATUS_OPR_STBY))) {
      if (status.amp_op_status != AMP_OP_STATUS_READY)
        state = 3;
      
      if (status.amp_band != status.selected_band)
        state = 3;

      if (status.amp_antenna_known && status.amp_antenna_comb != amplifier_preset_antenna())
        state = 3;
    }
  }

	if (error_handler_is_ptt_locked() == 1) {
		state = 3;
	}
    if (amplifier_presets_inhibited() || cat_power_inhibited() || computer_interface_is_active() || !eeprom_is_healthy() || bus_ping_capacity_exceeded() ||
        (status.function_status & (1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) state = 3;
	if (state == 0) {
		main_set_inhibit_state(INHIBIT_OK_TO_SEND);
		led_set_ptt(LED_STATE_PTT_OK);
    
    if (status.alarm_output == 1) {
      PORTB &= ~(1<<ALARM_OUTPUT_BIT);
      status.alarm_output = 0;
    }
	}
	else if (state == 1) {
    main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND);

    if (status.alarm_output == 0) {
      PORTB |= (1<<ALARM_OUTPUT_BIT);
      status.alarm_output = 1;
    }
    
		led_set_ptt(LED_STATE_PTT_INHIBIT);
	}
	else if (state == 2) {
		main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND_RADIO_TX);
		led_set_ptt(LED_STATE_PTT_ACTIVE);

    if (status.alarm_output == 1) {
      PORTB &= ~(1<<ALARM_OUTPUT_BIT);
      status.alarm_output = 0;
    }
	}
	else if (state == 3) {
		main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND);
		
    if (status.alarm_output == 0) {
      PORTB |= (1<<ALARM_OUTPUT_BIT);
      status.alarm_output = 1;
    }
    
    led_set_ptt(LED_STATE_PTT_INHIBIT);
	}
}

uint8_t main_get_ptt_interlock_input(void) {
  return(settings.ptt_interlock_input);
}

void main_set_inhibit_state(enum enum_inhibit_state state) {
	runtime_settings.inhibit_state = state;
}

enum enum_inhibit_state main_get_inhibit_state(void) {
	return(runtime_settings.inhibit_state);
}

void main_update_status_field(void ) {
  char frequency[25];
  if(cat_power_inhibited()) {
    if(cat_power_status()==CAT_POWER_FAILED) display_handler_set_status_field_text_P(23,PSTR("CAT power: not verified"));
    else display_handler_set_status_field_text_P(20,PSTR("CAT power: verifying"));
    return;
  }
  if(!(main_get_status_field_index()==STATUS_FIELD_AMP_STATUS && status.amp_op_status==AMP_OP_STATUS_ERROR) &&
     frequency_display_text(frequency,sizeof frequency,main_get_status_field_index()==STATUS_FIELD_FREQUENCY)) {
    display_handler_set_status_field_text(strlen(frequency),frequency); return;
  }
  if(main_get_status_field_index()==STATUS_FIELD_NONE) display_handler_set_status_field_text(0,"");
  if (main_get_status_field_index() == STATUS_FIELD_AMP_ON_OFF_STATUS) {
    if (status.amp_flags & (1<<AMP_STATUS_MAINS))
      display_handler_set_status_field_text_P(13,PSTR("Amp: Mains On"));
    else
      display_handler_set_status_field_text_P(14,PSTR("Amp: Mains Off"));
  }
    
  if (main_get_status_field_index() == STATUS_FIELD_AMP_OP_STBY_STATUS) {
    if (!(status.amp_flags & (1<<AMP_STATUS_MAINS)))
      display_handler_set_status_field_text_P(14,PSTR("Amp: Power off"));
    else if (status.amp_flags & (1<<AMP_STATUS_OPR_STBY))
      display_handler_set_status_field_text_P(12,PSTR("Amp: Operate"));
    else
      display_handler_set_status_field_text_P(12,PSTR("Amp: Standby"));    
  }

  if (main_get_status_field_index() == STATUS_FIELD_AMP_STATUS) {
    /*! Amp status */
    if (status.amp_op_status == AMP_OP_STATUS_READY) {
      display_handler_set_status_field_text_P(10,PSTR("Amp: Ready"));
    }
    else if (status.amp_op_status == AMP_OP_STATUS_ERROR) {
      display_handler_set_status_field_text_P(10,PSTR("Amp: ERROR"));
    }
    else if (status.amp_op_status == AMP_OP_STATUS_TUNING) {
      if(band_ctrl_segment_overridden()) {
        snprintf_P(frequency,sizeof frequency,PSTR("S%u* Amp: Tuning"),(unsigned)status.current_band_portion);
        display_handler_set_status_field_text(strlen(frequency),frequency);
      } else display_handler_set_status_field_text_P(11,PSTR("Amp: Tuning"));
    }
    else if (status.amp_op_status == AMP_OP_STATUS_OFF) {
      display_handler_set_status_field_text_P(8,PSTR("Amp: Off"));      
    }
    else if (status.amp_op_status == AMP_OP_STATUS_WARMUP) {
      display_handler_set_status_field_text_P(12,PSTR("Amp: Warmup"));
    }
    else if (status.amp_op_status == AMP_OP_STATUS_COOLDOWN) {
      display_handler_set_status_field_text_P(13,PSTR("Amp: Cooldown"));      
    }
    else {
      display_handler_set_status_field_text_P(12,PSTR("Amp: Standby"));      
    }    
  }

  if (main_get_status_field_index() == STATUS_FIELD_AMP_BAND_SEGMENT_STATUS) {
    char temp[25];
    char reported=status.amp_band && status.amp_band<=BAND_LEGACY_COUNT && status.amp_segment<6 ?
        '1'+status.amp_segment : '-';
    if(band_ctrl_segment_overridden())
      snprintf_P(temp,sizeof temp,PSTR("S%u* Amp S%c"),(unsigned)status.current_band_portion,reported);
    else snprintf_P(temp,sizeof temp,PSTR("S%c"),reported);

    display_handler_set_status_field_text(strlen(temp),temp);
  }
  
  if (main_get_status_field_index() == STATUS_FIELD_SHOW_RADIO_PTT_ON_OFF_STATUS) {
    if (runtime_settings.radio_ptt_output)
      display_handler_set_status_field_text_P(13,PSTR("Radio PTT: On"));
    else
      display_handler_set_status_field_text_P(14,PSTR("Radio PTT: Off"));
  }
  
  if (main_get_status_field_index() == STATUS_FIELD_SHOW_AMP_PTT_ON_OFF_STATUS) {
    if (runtime_settings.amplifier_ptt_output)
      display_handler_set_status_field_text_P(11,PSTR("Amp PTT: On"));
    else
      display_handler_set_status_field_text_P(12,PSTR("Amp PTT: Off"));
  }
  
  if (main_get_status_field_index() == STATUS_FIELD_SHOW_ROTATOR_FOCUS) {
    char index = antenna_ctrl_get_antenna_to_rotate();
    char temp[ANTENNA_TEXT_SIZE+9];
    
        
    if ((unsigned char)index < 4) {
      snprintf_P(temp,sizeof temp,PSTR("Rotate: %.*s"),ANTENNA_TEXT_SIZE,antenna_ctrl_get_antenna_text(index));

      display_handler_set_status_field_text(strlen(temp),temp);
    }
    else
      display_handler_set_status_field_text_P(12,PSTR("Rotate: None"));
  }
}

unsigned int main_get_ms_counter(void) {
  return(runtime.counter_ms);
}

static uint8_t last_ping_tx;

static uint8_t queue_ping(void)
{
    uint8_t tx=radio_get_ptt_status()!=0;
    uint8_t data[5]={DEVICE_ID_MAINBOX,settings.ptt_interlock_input,status.selected_band,
                     status.selected_ant,status.selected_rx_antenna};
    if(!bus_allowed_to_send() || !bus_tx_available()) return 0;
    if(tx) data[4]|=128;
    if(bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_PING,sizeof data,data)!=WMV_OK)
        return 0;
    last_ping_tx=tx;
    runtime.counter_ping_interval=0;
    return 1;
}

void send_ping(void)
{
    /* Explicit band/antenna changes also refresh local clients without bus sync. */
    queue_ping();
    main_update_mainbox_list(bus_get_address());
}

void application_poll_ping(void)
{
    /* Compare the aggregate PTT bit after sequencing. Intermediate radio and
     * amplifier outputs do not constitute separate TX/RX transitions. */
    if(runtime.counter_ping_interval<BUS_DEVICE_STATUS_MESSAGE_INTERVAL) {
        if((radio_get_ptt_status()!=0)==last_ping_tx || !bus_tx_idle()) return;
    }
    /* A busy bus defers an edge. Retry only the current state, and let a due
     * heartbeat use the normal queue even if other messages are pending. */
    if(queue_ping()) main_update_mainbox_list(bus_get_address());
}

void application_load_settings(void)
{
    uint8_t i;
    struct_ptt *ptt;
    rejected_band_locks=0;
    eeprom_read_table();
    radio_interface_load_eeprom(); antenna_ctrl_rx_ant_read_eeprom();
    eeprom_get_runtime_settings(&runtime_settings);
    eeprom_get_settings_structure(&settings); sequencer_load_eeprom();
    txrx_enabled=eeprom_get_txrx_enabled();
    sk3w_buttons=eeprom_get_sk3w_buttons();
    allow_band_followers=eeprom_get_allow_band_followers();
    ptt=sequencer_get_ptt_ptr();
    /* Old record-size fields were not consistently initialized, so validate
     * values without imposing a new EEPROM format/signature. */
    if(!eeprom_is_healthy() || !settings.network_address || settings.network_address==255 ||
       settings.network_device_is_master>1 ||
       settings.ptt_interlock_input>7 ||
       (settings.network_device_is_master && settings.network_device_count<=settings.network_address) ||
       radio_interface_get_model()>RADIO_MODEL_MAX ||
       radio_interface_get_interface()>RADIO_INTERFACE_BCD || radio_get_cat_enabled()>1 ||
       radio_interface_get_baudrate()>RADIO_SERIAL_BAUDRATE_57600 || radio_interface_get_stopbits()>2 ||
       (ptt->ptt_input&128u) || ptt->footswitch.active>7 || ptt->computer.active>7 || ptt->radio_sense.active>7)
        computer_interface_activate_setup();
    runtime_settings.powermeter_address=0;
    if(runtime_settings.lcd_backlight_value>100) runtime_settings.lcd_backlight_value=20;
    runtime_settings.radio_ptt_output=runtime_settings.radio_ptt_output==1;
    runtime_settings.amplifier_ptt_output=runtime_settings.amplifier_ptt_output==1;
    /* Local-mode menu changes last for this session only. Every restart restores
     * the Configurator default, even if shutdown saved a runtime override. */
    runtime_settings.ethernet_local_mode=0; /* Reserved legacy EEPROM byte. */
    runtime_settings.inhibit_state=INHIBIT_NOT_OK_TO_SEND;
    for(i=0;i<BAND_MAX;++i) if(runtime_settings.antenna_disabled[i]>15) runtime_settings.antenna_disabled[i]=0;
    runtime_settings.band_change_mode=main_get_default_band_change_mode();
}
void application_check_protection(void)
{
    uint8_t band=status.selected_band;
    /* Check rejected requests too: they may have released the selected band. */
    check_band_conflict();
    if(!band || band>BAND_MAX) return;
    if(!radio_get_ptt_status()) return;
    if(settings.powermeter_vswr_limit[band-1u] && powermeter_get_vswr()>=settings.powermeter_vswr_limit[band-1u])
        error_handler_set(ERROR_TYPE_HIGH_VSWR,1,0);
    if(settings.powermeter_ref_power_limit[band-1u] && powermeter_get_ref_power()>=settings.powermeter_ref_power_limit[band-1u])
        error_handler_set(ERROR_TYPE_HIGH_REF_POWER,1,0);
}
