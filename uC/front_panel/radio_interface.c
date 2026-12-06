/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * CAT parsing runs in the foreground; serial IRQs only move bytes.
 */
#include <avr/io.h>
#include <avr/pgmspace.h>
#include "radio_interface.h"
#include "cat_stream.h"
#include "cat_preamp.h"
#include "cat_power.h"
#include "frequency_display.h"
#include "usart.h"
#include "main.h"
#include "board.h"
#include "band_ctrl.h"
#include "eeprom.h"
#include "powermeter.h"
#include "display_handler.h"
#include "../internal_comm.h"
#include "../internal_comm_commands.h"
#include "../event_queue.h"
#include "../config_readback.h"
extern unsigned int main_flags;
static struct_radio_settings radio_settings;
static struct_radio_status radio_status;
static cat_stream decoder;
static uint8_t ptt_status;
static uint8_t no_poll_tx=CONFIG_RADIO_NO_POLL_TX_DEFAULT;
static uint8_t rx_preamp,cat_usb,preamp_main_band;
static uint8_t poll_watch_active;
static uint32_t poll_last_response;
static uint8_t frequency_known,cat_band;
static uint32_t frequency_at;
static uint32_t frequency_hz;
static uint8_t active_polling(void)
{
    return radio_settings.cat_enabled==1 && radio_settings.interface_type!=RADIO_INTERFACE_CAT_MON &&
        radio_settings.radio_model<=RADIO_MODEL_MAX && radio_settings.radio_model!=RADIO_MODEL_FT1000 &&
        !usart_cat_monitoring();
}
static void poll_watchdog(uint32_t now)
{
    uint16_t window=(uint16_t)radio_settings.poll_interval*10u;
    if(!active_polling()) { poll_watch_active=0; return; }
    /* A transmission gets a fresh allowance after release, even when the user
     * allows read-only CAT polling during TX. Never release a band during TX. */
    if(radio_get_ptt_status()) { poll_last_response=now; return; }
    if(window<RADIO_POLL_RESPONSE_MS) window=RADIO_POLL_RESPONSE_MS;
    if(poll_watch_active && (uint32_t)(now-poll_last_response)>=(uint32_t)window*RADIO_POLL_MISSED_LIMIT) {
        poll_watch_active=0;
        radio_communicaton_timeout();
        radio_status.communication_lost=1;
        /* Use the normal band-change path, including route release,
         * inhibit, acknowledgements and PTT guards. No direct relay writes. */
        if(radio_settings.interface_type==RADIO_INTERFACE_CAT_POLL) main_flags|=1u<<FLAG_POLL_RADIO;
    }
}
struct_radio_settings *radio_settings_get_ptr(void) { return &radio_settings; }
void radio_interface_init(void)
{
    static const uint16_t divisors[] PROGMEM={767,383,191,95,63,47,31,23,15};
    uint8_t power,frequency_seconds,segment_seconds;
    eeprom_get_radio_features(&power,&frequency_seconds,&segment_seconds);
    cat_power_init(radio_settings.radio_model,power);
    frequency_display_init(frequency_seconds,segment_seconds);
    cat_stream_init(&decoder,radio_settings.radio_model,radio_settings.civ_addr);
    poll_watch_active=preamp_main_band=frequency_known=cat_band=0;
    frequency_hz=0;
    radio_status.current_freq=0; radio_status.current_band=BAND_UNDEFINED;
    radio_status.band_known=radio_status.communication_lost=0;
    usart_set_cat_mode(radio_settings.cat_enabled==1,radio_settings.radio_model);
    usart_set_cat_usb(cat_usb);
    cat_preamp_init(radio_settings.radio_model,radio_settings.cat_enabled ? rx_preamp : 0);
    if(radio_settings.cat_enabled==1 && radio_settings.baudrate<=RADIO_SERIAL_BAUDRATE_57600) {
        uint16_t divider=pgm_read_word(divisors+radio_settings.baudrate);
        usart1_init(divider,radio_settings.stopbits); usart3_init(divider,radio_settings.stopbits);
    }
}
void radio_process_tasks(void)
{
    uint8_t count=64,byte,result,complete;
    uint8_t use_cat=radio_settings.interface_type==RADIO_INTERFACE_CAT_POLL || radio_settings.interface_type==RADIO_INTERFACE_CAT_MON;
    uint16_t freq;
    if(!radio_settings.cat_enabled) { poll_watch_active=0; return; }
    while(count-- && (result=usart_receive(&byte))!=0) {
        if(result==2 || result==USART_RX_INVALIDATE) {
            preamp_main_band=0;
            radio_communicaton_timeout();
            cat_power_lost();
            if(result==2) break;
            continue; /* A broken auxiliary CAT frame must not change a BCD band. */
        }
        if(result>USART_RX_BINARY) cat_stream_binary_start(&decoder,result-USART_RX_BINARY);
        complete=0;
        {
            complete=cat_stream_byte(&decoder,byte,event_queue_time(),&freq);
            if(decoder.frame_length) {
                if(cat_preamp_active()) {
                    /* Recompute MAIN's band only on a complete radio frame, not
                     * on every idle foreground loop. TX/split band is separate. */
                    preamp_main_band=(decoder.valid&1u) && decoder.vfo_hz[0]/1000u<=UINT16_MAX ?
                        radio_freq_to_band((uint16_t)(decoder.vfo_hz[0]/1000u)) : 0;
                    cat_preamp_frame(decoder.prefix,decoder.frame_length,event_queue_time());
                }
                cat_power_frame(decoder.prefix,decoder.frame_length);
            }
        }
        if(complete) {
            radio_status.current_freq=freq;
            cat_band=radio_freq_to_band(freq);
            cat_stream_tx_hz(&decoder,&frequency_hz);
            if(decoder.frequency_observed) { frequency_at=event_queue_time(); frequency_known=1; }
            if(use_cat) { radio_status.current_band=cat_band; radio_status.band_known=1; }
            radio_status.communication_lost=0;
            /* An unchanged but valid frequency is still a live radio. Noise,
             * partial replies and unrelated CAT commands do not refresh this. */
            if(cat_stream_take_response(&decoder)) {
                poll_last_response=frequency_at=event_queue_time(); frequency_known=1;
                cat_power_frequency(cat_band);
            }
        }
    }
    if(radio_settings.radio_model>=RADIO_MODEL_FT1000MP && radio_settings.radio_model<=RADIO_MODEL_MAX &&
       !cat_stream_tx_frequency(&decoder,&freq)) {
        frequency_known=cat_band=0; radio_status.current_freq=0;
        if(use_cat) radio_status.current_band=BAND_UNDEFINED;
    }
    poll_watchdog(event_queue_time());
    if(cat_preamp_active() && (!cat_power_busy() || cat_preamp_busy())) cat_preamp_poll(status.selected_rx_antenna && !(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)),
        preamp_main_band,radio_get_ptt_status(),event_queue_time());
    if(!(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) cat_power_poll(radio_get_ptt_status(),event_queue_time());
    usart3_poll_continue(radio_poll_allowed(),radio_get_ptt_status());
}
unsigned int radio_get_current_freq(void) { return radio_status.current_freq; }
static uint8_t frequency_fresh(void)
{
    uint16_t limit=(uint16_t)radio_settings.poll_interval*20u+2000u;
    if(limit<5000u) limit=5000u;
    return radio_settings.cat_enabled && frequency_known && (uint32_t)(event_queue_time()-frequency_at)<limit;
}
unsigned int radio_get_cat_frequency(void) { return frequency_fresh() ? radio_status.current_freq : 0; }
uint32_t radio_get_frequency_hz(void)
{
    return frequency_fresh() ? frequency_hz : 0;
}
unsigned char radio_get_current_band(void) {
    /* Preserve the physical BCD observation. Fresh CAT only resolves codes
     * that cannot distinguish 60 m; expiry immediately restores the fallback. */
    if(radio_settings.interface_type==RADIO_INTERFACE_BCD && radio_status.band_known &&
       cat_band==BAND_60M && frequency_fresh() &&
       (radio_status.current_band==BAND_40M ||
        (!radio_status.current_band && radio_settings.radio_model==RADIO_MODEL_ELECRAFT_K3)))
        return BAND_60M;
    return radio_status.current_band;
}
void radio_set_current_band(unsigned char band) {
    if(band<=BAND_MAX) { radio_status.current_band=band; radio_status.band_known=1; }
}
unsigned char radio_is_offline(void) {
    if(radio_settings.interface_type==RADIO_INTERFACE_BCD)
        return radio_status.band_known && !radio_get_current_band();
    return radio_settings.interface_type==RADIO_INTERFACE_CAT_POLL && radio_status.communication_lost;
}
unsigned char radio_get_band_portion(void)
{
    return band_ctrl_frequency_segment(radio_get_current_band(),radio_status.current_freq);
}
unsigned char radio_freq_to_band(unsigned int freq)
{
    uint8_t band;
    if(freq) for(band=1;band<=BAND_MAX;++band)
        if(freq>=band_ctrl_low_limit(band) && freq<=band_ctrl_high_limit(band)) return band;
    return BAND_UNDEFINED;
}
unsigned char radio_poll_allowed(void)
{
    return !radio_get_ptt_status() || (!no_poll_tx && radio_settings.cat_enabled==1 &&
        radio_settings.interface_type!=RADIO_INTERFACE_CAT_MON);
}
/* Preserve the UART's reply ownership after a timeout. In particular, ASCII
 * cannot safely issue another batch while a late private reply is possible. */
static uint8_t send_poll(const uint8_t *request,uint8_t length)
{
    uint8_t result=usart3_poll(request,length);
    if(result==2) poll_watch_active=0;
    else if(active_polling() && !poll_watch_active) {
        poll_last_response=event_queue_time(); poll_watch_active=1;
    }
    return !result;
}
unsigned char radio_poll_status(void)
{
    uint8_t request[7]={0xfe,0xfe,0,RADIO_CIV_CONTROLLER,0x1c,3,0xfd};
    uint8_t bcd_result=1;
    if(!radio_poll_allowed()) return 1;
    if(radio_settings.interface_type==RADIO_INTERFACE_BCD && !radio_get_ptt_status())
        bcd_result=!internal_comm_add_tx_message(INT_COMM_GET_BAND_BCD_STATUS,0,0);
    if(cat_preamp_busy() || cat_power_busy()) return bcd_result;
    if(radio_settings.interface_type==RADIO_INTERFACE_CAT_MON || !radio_settings.cat_enabled) return bcd_result;
    if(radio_settings.radio_model==RADIO_MODEL_ICOM || radio_settings.radio_model==RADIO_MODEL_ICOM_TX) {
        request[2]=radio_settings.civ_addr;
        if(radio_settings.radio_model==RADIO_MODEL_ICOM) {
            request[4]=3; request[5]=0xfd;
            return send_poll(request,6);
        }
        return send_poll(request,7);
    }
    if(radio_settings.radio_model==RADIO_MODEL_KENWOOD) return send_poll((const uint8_t*)"IF;",3);
    if(radio_settings.radio_model==RADIO_MODEL_FT1000MP || radio_settings.radio_model==RADIO_MODEL_FT1000MKV) {
        static const uint8_t binary_poll[]={0,0,0,0,0xfa,0,0,0,3,0x10};
        return send_poll(binary_poll,sizeof binary_poll);
    }
    if(radio_settings.radio_model==RADIO_MODEL_FTDX101 || radio_settings.radio_model==RADIO_MODEL_FT2000)
        return send_poll((const uint8_t*)"FT;IF;OI;",9);
    if(radio_settings.radio_model==RADIO_MODEL_ELECRAFT_K3) return send_poll((const uint8_t*)"IF;FA;FB;",9);
    if(radio_settings.radio_model==RADIO_MODEL_TS590) return send_poll((const uint8_t*)"IF;FA;FB;FT;",12);
    return 1;
}
unsigned char radio_control_tx_context(void)
{
    if(!usart3_control(CAT_CONTROL_TX_CONTEXT,0)) return 0;
    decoder.refreshed=0; return 1;
}
void radio_communicaton_timeout(void)
{
    preamp_main_band=frequency_known=cat_band=0;
    cat_stream_init(&decoder,radio_settings.radio_model,radio_settings.civ_addr);
    radio_status.current_freq=0;
    if(radio_settings.interface_type==RADIO_INTERFACE_CAT_POLL || radio_settings.interface_type==RADIO_INTERFACE_CAT_MON) {
        radio_status.current_band=BAND_UNDEFINED; radio_status.band_known=0;
    }
}
void radio_interface_load_eeprom(void)
{
    eeprom_get_radio_settings_structure(&radio_settings);
    no_poll_tx=eeprom_get_radio_poll_policy();
    rx_preamp=eeprom_get_rx_preamp();
    cat_usb=eeprom_get_cat_usb();
}
void radio_interface_set_no_poll_tx(unsigned char enabled) { no_poll_tx=!!enabled; }
unsigned char radio_interface_get_no_poll_tx(void) { return no_poll_tx; }
unsigned char radio_get_cat_enabled(void) { return radio_settings.cat_enabled; }
unsigned char radio_interface_rx_preamp_available(void)
{ return radio_settings.cat_enabled && cat_preamp_supported(radio_settings.radio_model); }
unsigned char radio_interface_get_rx_preamp(void) { return rx_preamp; }
void radio_interface_set_rx_preamp(unsigned char setting)
{
    if(setting>3 || radio_get_ptt_status() || (setting && !radio_interface_rx_preamp_available()) || setting==rx_preamp) return;
    eeprom_set_rx_preamp(setting); rx_preamp=setting;
    cat_preamp_set_mode(setting);
}
void radio_ptt_active(void) {
	if (runtime_settings.radio_ptt_output) {
		/* Activate the PTT to the radio */
		PORTJ |= (1<<3);
		
		ptt_status |= (1<<RADIO_FLAG_RADIO_PTT);
		main_update_ptt_status();
		
        powermeter_set_active(runtime_settings.powermeter_address || main_get_powermeter_address(status.selected_band-1));
        display_handler_repaint();
	}
}

/*! \brief Deactivate the radio PTT */
void radio_ptt_deactive(void) {
	/* Deactivate the PTT to the radio */
	PORTJ &= ~(1<<3);
	
	ptt_status &= ~(1<<RADIO_FLAG_RADIO_PTT);
	main_update_ptt_status();
	
    /* A menu edit can remove the source while PTT is held. Always release
     * the transient power view, independent of the current source address. */
    powermeter_set_active(0);
    display_handler_repaint();
  
}

/*! \brief Enable the TX ACTIVE output */
void radio_tx_active(void) {
	PORTG |= (1<<TX_ACTIVE_OUTPUT_BIT);
	
	ptt_status |= (1<<RADIO_FLAG_TX_ACTIVE);
	main_update_ptt_status();
}

/*! \brief Disable the TX ACTIVE output */
void radio_tx_deactive(void) {
	/* Deactivate the PTT to the radio */
	PORTG &= ~(1<<TX_ACTIVE_OUTPUT_BIT);
	
	ptt_status &= ~(1<<RADIO_FLAG_TX_ACTIVE);
	/* A driver discovered during TX may now need startup cleanup. Refresh its
	 * inhibit before a held source can re-key at the end of the release tail. */
	main_update_critical_list();
	main_update_ptt_status();
}
/*! \brief Set the inhibit signal to high */
void radio_inhibit_high(void) {
	//This signal is inverted in hardware, because of a transistor output with pullup
	PORTE &= ~(1<<RADIO_INHIBIT_OUTPUT_BIT);
}

/*! \brief Set the inhibit signal to low */
void radio_inhibit_low(void) {
	//This signal is inverted in hardware, because of a transistor output with pullup
	PORTE |= (1<<RADIO_INHIBIT_OUTPUT_BIT);
}

/*! \brief Retrieve the ptt status, defines can be found in radio_interface.h */
unsigned char radio_get_ptt_status(void) {
	return(ptt_status);
}

void radio_amp_ptt_active(void) {
	if (runtime_settings.amplifier_ptt_output) {
		PORTE |= (1<<AMPLIFIER_OUTPUT_BIT);
	
		ptt_status |= (1<<RADIO_FLAG_AMP_PTT);
		main_update_ptt_status();
	}
}

//! \brief Deactivate PTT amp
void radio_amp_ptt_deactive(void) {
	PORTE &= ~(1<<AMPLIFIER_OUTPUT_BIT);
	
	ptt_status &= ~(1<<RADIO_FLAG_AMP_PTT);
	main_update_ptt_status();
}


void radio_interface_set_model(unsigned char value) { radio_settings.radio_model=value; }
unsigned char radio_interface_get_model(void) { return radio_settings.radio_model; }
void radio_interface_set_interface(unsigned char value) { radio_settings.interface_type=value; }
unsigned char radio_interface_get_interface(void) { return radio_settings.interface_type; }
void radio_interface_set_baudrate(unsigned char value) { radio_settings.baudrate=value; }
unsigned char radio_interface_get_baudrate(void) { return radio_settings.baudrate; }
void radio_interface_set_stopbits(unsigned char value) { radio_settings.stopbits=value; }
unsigned char radio_interface_get_stopbits(void) { return radio_settings.stopbits; }
void radio_interface_set_civ_addr(unsigned char value) { radio_settings.civ_addr=value; }
unsigned char radio_interface_get_civ_addr(void) { return radio_settings.civ_addr; }
void radio_interface_set_ptt_input(unsigned char value) { radio_settings.ptt_input=value; }
unsigned char radio_interface_get_ptt_input(void) { return radio_settings.ptt_input; }
void radio_interface_set_poll_interval(unsigned char value) { radio_settings.poll_interval=value; }
unsigned char radio_interface_get_poll_interval(void) { return radio_settings.poll_interval; }
