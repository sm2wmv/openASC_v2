/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Rendering has no application side effects. One bounded editor owns input.
 */
#include <stdio.h>
#include <string.h>
#include <avr/pgmspace.h>
#include "menu.h"
#include "main.h"
#include "glcd.h"
#include "fonts.h"
#include "radio_interface.h"
#include "errors.h"
#include "led_control.h"
#include "display_handler.h"
#include "version.h"
#include "powermeter.h"
#include "ethernet.h"
#include "cat_power.h"
#include "eeprom.h"
#include "event_handler.h"
#include "antenna_ctrl.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
#include "../controller_protocol.h"
#define MENU_COUNT 14
#define ERROR_ROWS 4
static uint8_t position,editing,choice,error_offset,edit_band,automatic_errors;
static const char headings[MENU_COUNT][17] PROGMEM={
    "Band change","Radio PTT","Amplifier PTT","Backlight","Information",
    "Miscellaneous","Powermeter","Antenna status","Power amplifier","Errors","Ethernet","Radio power","Band power","RX preamp"
};
static const char preamps[4][17] PROGMEM={"Disabled","IPO / Preamp off","AMP 1","AMP 2"};
static const char errors[NR_OF_ERRORS][18] PROGMEM={
    "Bus resend","No bus sync","Bus TX queue full","Bus receive full",
    "Int. comm resend","Ant drv timeout","Band drv timeout","High VSWR",
    "Band in use","Int comm. TX full","Int comm. RX full","Event queue full",
    "High ref power","PA Error","Rotator Error","Settings storage"
};
static const char bands[BAND_MAX+1][5] PROGMEM={"None","160m","80m","40m","30m","20m","17m","15m","12m","10m","60m","6m"};
static uint8_t band_valid(void) { return status.selected_band && status.selected_band<=BAND_MAX; }
unsigned char menu_read_value(unsigned char item,uint16_t *value)
{
    switch(item) {
    case CTRL_BAND_MODE: *value=runtime_settings.band_change_mode; break;
    case CTRL_RADIO_PTT: *value=runtime_settings.radio_ptt_output; break;
    case CTRL_AMP_PTT: *value=runtime_settings.amplifier_ptt_output; break;
    case CTRL_BACKLIGHT: *value=runtime_settings.lcd_backlight_value; break;
    case CTRL_METER: *value=runtime_settings.powermeter_address; break;
    case CTRL_ANT_DISABLED: if(!band_valid()) return 0; *value=runtime_settings.antenna_disabled[status.selected_band-1u]; break;
    case CTRL_RADIO_POWER: *value=cat_power_enabled(); break;
    case CTRL_BAND_POWER: if(!band_valid()) return 0; *value=eeprom_get_band_power(status.selected_band); break;
    case CTRL_RX_PREAMP: *value=radio_interface_get_rx_preamp(); break;
    default: return 0;
    }
    return 1;
}
unsigned char menu_write_value(unsigned char item,uint16_t value)
{
    uint16_t old;
    if(!menu_read_value(item,&old)) return CTRL_UNSUPPORTED;
    if(editing && position==item) return CTRL_BUSY; /* Physical editor has priority. */
    if(radio_get_ptt_status() && item!=CTRL_BACKLIGHT && item!=CTRL_METER) return CTRL_PTT;
    switch(item) {
    case CTRL_BAND_MODE:
        if(value>1) return CTRL_INVALID;
        main_set_band_change_mode((uint8_t)value); set_knob_function(KNOB_FUNCTION_AUTO); break;
    case CTRL_RADIO_PTT: case CTRL_AMP_PTT:
        if(value>1) return CTRL_INVALID;
        if(item==CTRL_RADIO_PTT) runtime_settings.radio_ptt_output=(uint8_t)value;
        else runtime_settings.amplifier_ptt_output=(uint8_t)value;
        main_update_status_field(); break;
    case CTRL_BACKLIGHT:
        if(value>100) return CTRL_INVALID;
        runtime_settings.lcd_backlight_value=(uint8_t)value; display_handler_set_backlight((uint8_t)value); break;
    case CTRL_METER:
        if(value>254) return CTRL_INVALID;
        runtime_settings.powermeter_address=(uint8_t)value; if(old!=value) powermeter_reset_values(); break;
    case CTRL_ANT_DISABLED:
        if(value>15) return CTRL_INVALID;
        event_set_antenna_disabled((uint8_t)value); break;
    case CTRL_RADIO_POWER:
        if(value>1) return CTRL_INVALID;
        cat_power_set_enabled((uint8_t)value); break;
    case CTRL_BAND_POWER:
        if(value>(radio_interface_get_model()==RADIO_MODEL_FTDX101 ? 200u : 110u) ||
           (radio_interface_get_model()==RADIO_MODEL_FTDX101 && value && value<5)) return CTRL_INVALID;
        eeprom_set_band_power(status.selected_band,(uint8_t)value); break;
    case CTRL_RX_PREAMP:
        if(!radio_interface_rx_preamp_available()) return CTRL_UNSUPPORTED;
        if(value>3) return CTRL_INVALID;
        radio_interface_set_rx_preamp((uint8_t)value); break;
    default: return CTRL_UNSUPPORTED;
    }
    display_handler_repaint(); return CTRL_OK;
}
void menu_clear_errors(void)
{
    uint8_t sync=error_handler_get_state(ERROR_TYPE_BUS_SYNC);
    if(radio_get_ptt_status()) return;
    error_handler_clear_latched(); error_offset=0;
    if(sync) main_set_new_band(BAND_UNDEFINED);
}
static uint8_t error_count(void)
{
    uint8_t i,n=0;
    for(i=0;i<NR_OF_ERRORS;++i) n+=error_handler_get_state(i)!=0;
    return n;
}
static void line(uint8_t row,const char *text)
{
    if(row<5) glcd_text(4,17+9u*row,FONT_SEVEN_DOT,(char*)text,(uint8_t)strlen(text));
}
static void line_P(uint8_t row,const char *text)
{
    char buffer[26];
    strncpy_P(buffer,text,sizeof buffer-1u); buffer[sizeof buffer-1u]=0; line(row,buffer);
}
static void error_text(uint8_t type,char *text,uint8_t size)
{
    wmv_failure failure;
    memcpy_P(text,errors[type],sizeof errors[0]); text[sizeof errors[0]]=0;
    if(type==ERROR_TYPE_BAND_IN_USE) {
        uint8_t band=error_handler_get_blocking_band();
        if(band && band<=BAND_MAX) {
            char name[5]; memcpy_P(name,bands[band],sizeof name);
            snprintf_P(text,size,PSTR("Band in use (%s)"),name);
        }
    } else if(type==ERROR_TYPE_BUS_RESEND && bus_get_failure(&failure)) {
        if(failure.reason==WMV_FAILURE_ACK)
            snprintf_P(text,size,PSTR("Resend A%u C%02X x%u"),
                (unsigned)failure.address,(unsigned)failure.command,(unsigned)failure.attempts);
        else {
            const char *label=PSTR("Bad msg");
            if(failure.reason==WMV_FAILURE_TX) label=PSTR("TX stall");
            else if(failure.reason==WMV_FAILURE_FULL) label=PSTR("TX full");
            else if(failure.reason==WMV_FAILURE_UNSYNCHRONIZED) label=PSTR("No sync");
            strcpy_P(text,label);
            {
                uint8_t used=(uint8_t)strlen(text);
                snprintf_P(text+used,size-used,PSTR(" A%u C%02X"),(unsigned)failure.address,(unsigned)failure.command);
            }
        }
    }
}
static uint8_t current_choice(void)
{
    switch(position) {
    case MENU_POS_BAND_MODE: return runtime_settings.band_change_mode!=BAND_CHANGE_MODE_MANUAL;
    case MENU_POS_RADIO_PTT: return !runtime_settings.radio_ptt_output;
    case MENU_POS_AMP_PTT: return !runtime_settings.amplifier_ptt_output;
    case MENU_POS_RADIO_POWER: return !cat_power_enabled();
    case MENU_POS_RX_PREAMP: return radio_interface_get_rx_preamp();
    default: return 0;
    }
}
static void draw_choices(void)
{
    uint8_t i,selected=editing ? choice : current_choice();
    if(position==MENU_POS_BAND_MODE) { line_P(0,PSTR("Manual")); line_P(1,PSTR("Auto")); }
    else if(position==MENU_POS_RX_PREAMP) { for(i=0;i<4;++i) line_P(i,preamps[i]); }
    else if(position==MENU_POS_MISC) line_P(0,PSTR("Reboot"));
    else { line_P(0,PSTR("ON")); line_P(1,PSTR("OFF")); }
    if(editing) glcd_invert_area(2,118,16+selected*9u,24+selected*9u);
    else { glcd_text(116,17+selected*9u,FONT_SEVEN_DOT,"*",1); }
    if(editing && radio_get_ptt_status()) line_P(4,PSTR("Release PTT to apply"));
}
void menu_show(unsigned char pos)
{
    char text[26];
    uint8_t i,n,shown=0,band_visible=0;
    if(pos>=MENU_COUNT) return;
    if(pos!=position) automatic_errors=0;
    position=pos;
    if((position==MENU_POS_BAND_POWER || position==MENU_POS_ANT_STATUS) && editing && edit_band!=status.selected_band) editing=0;
    glcd_clear();
    memcpy_P(text,headings[pos],sizeof headings[0]); text[sizeof headings[0]]=0;
    glcd_text(0,0,FONT_NINE_DOT,text,(uint8_t)strlen(text)); glcd_line(0,127,12);
    switch(pos) {
    case MENU_POS_BAND_MODE: case MENU_POS_RADIO_PTT: case MENU_POS_AMP_PTT: case MENU_POS_MISC: case MENU_POS_RADIO_POWER:
        draw_choices(); break;
    case MENU_POS_RX_PREAMP:
        if(!radio_get_cat_enabled()) line_P(0,PSTR("CAT disabled"));
        else if(!radio_interface_rx_preamp_available()) line_P(0,PSTR("Unsupported radio"));
        else draw_choices();
        break;
    case MENU_POS_BAND_POWER:
        if(!band_valid()) { line_P(0,PSTR("No band selected")); break; }
        { char band[5]; memcpy_P(band,bands[status.selected_band],5);
          snprintf_P(text,sizeof text,PSTR("Band: %s"),band); line(0,text); }
        n=editing ? choice : eeprom_get_band_power(status.selected_band);
        if(n) { snprintf_P(text,sizeof text,PSTR("Power: %u W"),(unsigned)n); line(1,text); }
        else line_P(1,PSTR("Power: Unchanged"));
        if(editing) glcd_invert_area(2,118,25,33);
        if(editing && radio_get_ptt_status()) line_P(4,PSTR("Release PTT to apply"));
        break;
    case MENU_POS_BACKLIGHT_LEVEL:
        snprintf_P(text,sizeof text,PSTR("Level: %u%%"),runtime_settings.lcd_backlight_value); line(0,text); break;
    case MENU_POS_SHOW_POWERMETER_ADDR:
        if(!runtime_settings.powermeter_address) line_P(0,PSTR("Address: AUTO"));
        else { snprintf_P(text,sizeof text,PSTR("Address: %u"),runtime_settings.powermeter_address); line(0,text); }
        break;
    case MENU_POS_SHOW_INFO:
        snprintf_P(text,sizeof text,PSTR("Version: %s"),VERSION); line(0,text);
        snprintf_P(text,sizeof text,PSTR("Address: %u"),bus_get_address()); line(1,text); break;
    case MENU_POS_ANT_STATUS:
        if(!band_valid()) { line_P(0,PSTR("No band selected")); break; }
        n=runtime_settings.antenna_disabled[status.selected_band-1u]&15u;
        for(i=0;i<4;++i) {
            uint8_t length=antenna_ctrl_get_antenna_text_length(i);
            if(length>19) length=19;
            if(length) snprintf_P(text,sizeof text,PSTR("[%c] %.*s"),(n&(1u<<i)) ? ' ' : 'x',length,antenna_ctrl_get_antenna_text(i));
            else snprintf_P(text,sizeof text,PSTR("[%c] A%u"),(n&(1u<<i)) ? ' ' : 'x',i+1u);
            line(i,text);
        }
        if(editing) { line_P(4,PSTR("Done")); glcd_invert_area(2,118,16+choice*9u,24+choice*9u); }
        break;
    case MENU_POS_ETHERNET:
        if(ethernet_get_chip_enabled()) {
            const struct_setting *settings=main_get_settings_ptr();
            const uint8_t *address=settings->ethernet_ip_addr;
            snprintf_P(text,sizeof text,PSTR("IP: %u.%u.%u.%u"),
                (unsigned)address[0],(unsigned)address[1],(unsigned)address[2],(unsigned)address[3]); line(0,text);
            address=settings->ethernet_gateway;
            /* The abbreviated label keeps even 255.255.255.255 within 128 pixels. */
            snprintf_P(text,sizeof text,PSTR("GW: %u.%u.%u.%u"),
                (unsigned)address[0],(unsigned)address[1],(unsigned)address[2],(unsigned)address[3]); line(1,text);
            snprintf_P(text,sizeof text,PSTR("Main: %u"),settings->ethernet_port); line(2,text);
            snprintf_P(text,sizeof text,PSTR("Control: %u"),ethernet_get_control_port()); line(3,text);
        } else line_P(0,PSTR("No Ethernet module"));
        break;
    case MENU_POS_AMP_STATUS:
        line_P(0,(status.amp_flags&(1u<<AMP_STATUS_MAINS)) ? PSTR("Mains: ON") : PSTR("Mains: OFF"));
        line_P(1,(status.amp_flags&(1u<<AMP_STATUS_OPR_STBY)) ? PSTR("Mode: Operate") : PSTR("Mode: Standby"));
        switch(status.amp_op_status) {
        case AMP_OP_STATUS_READY: line_P(2,PSTR("Status: Ready")); break;
        case AMP_OP_STATUS_ERROR: line_P(2,PSTR("Status: ERROR")); break;
        case AMP_OP_STATUS_TUNING: line_P(2,PSTR("Status: Tuning")); break;
        case AMP_OP_STATUS_OFF: line_P(2,PSTR("Status: Amp off")); break;
        case AMP_OP_STATUS_WARMUP: line_P(2,PSTR("Status: Warmup")); break;
        case AMP_OP_STATUS_COOLDOWN: line_P(2,PSTR("Status: Cooldown")); break;
        default: line_P(2,PSTR("Status: Standby")); break;
        }
        {
            char band[5]; memcpy_P(band,bands[status.amp_band<=BAND_MAX ? status.amp_band : 0],5);
            snprintf_P(text,sizeof text,PSTR("Band: %s / %u"),band,(unsigned)status.amp_segment+1u); line(3,text);
        }
        if(status.amp_antenna_known) { snprintf_P(text,sizeof text,PSTR("Antenna: %u"),status.amp_antenna_comb); line(4,text); }
        else line_P(4,PSTR("Antenna: N/A"));
        break;
    case MENU_POS_SHOW_ERRORS:
        n=error_count();
        if(!n) { line_P(0,PSTR("No errors")); break; }
        /* An error may clear between inputs; never leave an empty last page. */
        if(error_offset>=n) error_offset=(n-1u)/ERROR_ROWS*ERROR_ROWS;
        for(i=0,n=0;i<NR_OF_ERRORS && shown<ERROR_ROWS;++i) if(error_handler_get_state(i)) {
            if(n++>=error_offset) {
                error_text(i,text,sizeof text); line(shown++,text);
                if(i==ERROR_TYPE_BAND_IN_USE) band_visible=1;
            }
        }
        if(error_count()==1 && band_visible) {
            if(error_handler_get_band_address()) {
                snprintf_P(text,sizeof text,PSTR("openASC address: %u"),(unsigned)error_handler_get_band_address()); line(1,text);
            }
            strcpy_P(text,PSTR("Clears when free"));
        } else if(band_visible && error_handler_get_band_address())
            snprintf_P(text,sizeof text,PSTR("P%u/%u Band box: %u"),error_offset/ERROR_ROWS+1u,
                (error_count()+ERROR_ROWS-1u)/ERROR_ROWS,(unsigned)error_handler_get_band_address());
        else snprintf_P(text,sizeof text,PSTR("P%u/%u  Push: clear"),error_offset/ERROR_ROWS+1u,(error_count()+ERROR_ROWS-1u)/ERROR_ROWS);
        line(4,text); break;
    default: break;
    }
    if(editing && (pos==MENU_POS_BACKLIGHT_LEVEL || pos==MENU_POS_SHOW_POWERMETER_ADDR))
        glcd_invert_area(2,118,16,24);
    glcd_update_all();
}
void menu_init(void) { menu_reset(); }
void menu_reset(void) { position=editing=choice=error_offset=automatic_errors=0; }
unsigned char menu_curr_pos(void) { return position; }
void menu_set_pos(unsigned char pos)
{ if(pos<MENU_COUNT) { position=pos; editing=0; error_offset=automatic_errors=0; } }
void menu_open_errors(void)
{
    uint8_t automatic=!(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) || automatic_errors;
    menu_reset(); position=MENU_POS_SHOW_ERRORS; automatic_errors=automatic;
    status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE;
    led_set_menu(LED_STATE_ON);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_MENU);
}
void menu_band_conflict_cleared(void)
{
    uint8_t close=automatic_errors && position==MENU_POS_SHOW_ERRORS &&
        (status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) && !error_count();
    automatic_errors=0;
    if(close) {
        menu_reset(); status.function_status&=~(1u<<FUNC_STATUS_MENU_ACTIVE);
        led_set_menu(LED_STATE_OFF); display_handler_prev_view();
    }
}
static void scroll(uint8_t up)
{
    if(!editing) {
        if(position==MENU_POS_SHOW_ERRORS) {
            if(up && error_offset+ERROR_ROWS<error_count()) { error_offset+=ERROR_ROWS; return; }
            if(!up && error_offset) { error_offset-=ERROR_ROWS; return; }
        }
        error_offset=automatic_errors=0;
        position=up ? (position+1u)%MENU_COUNT : (position ? position-1u : MENU_COUNT-1u);
        return;
    }
    if(position==MENU_POS_BAND_MODE || position==MENU_POS_RADIO_PTT || position==MENU_POS_AMP_PTT || position==MENU_POS_RADIO_POWER) choice=up ? 1 : 0;
    else if(position==MENU_POS_RX_PREAMP) {
        if(up && choice<3) ++choice;
        else if(!up && choice) --choice;
    }
    else if(position==MENU_POS_ANT_STATUS) {
        choice=up ? (choice+1u)%5u : (choice ? choice-1u : 4);
    }
    else if(position==MENU_POS_BAND_POWER) {
        uint8_t yaesu=radio_interface_get_model()==RADIO_MODEL_FTDX101;
        if(up && choice<(yaesu ? 200 : 110)) choice=yaesu && choice<5 ? 5 : choice+1u;
        else if(!up && choice) choice=yaesu && choice<=5 ? 0 : choice-1u;
    }
    else {
        uint8_t *value=0,maximum=255;
        if(position==MENU_POS_BACKLIGHT_LEVEL) { value=&runtime_settings.lcd_backlight_value; maximum=100; }
        else if(position==MENU_POS_SHOW_POWERMETER_ADDR) { value=&runtime_settings.powermeter_address; maximum=254; }
        if(value) {
            uint8_t previous=*value;
            if(up && *value<maximum) ++*value;
            if(!up && *value) --*value;
            if(position==MENU_POS_BACKLIGHT_LEVEL) display_handler_set_backlight(*value);
            if(position==MENU_POS_SHOW_POWERMETER_ADDR && *value!=previous) powermeter_reset_values();
        }
    }
}
static void press(void)
{
    if(editing) {
        if(position==MENU_POS_ANT_STATUS) {
            if(edit_band!=status.selected_band || choice==4) { editing=0; return; }
            if(band_valid() && !radio_get_ptt_status())
                event_set_antenna_disabled(runtime_settings.antenna_disabled[edit_band-1u]^(1u<<choice));
            return;
        }
        if(position==MENU_POS_BAND_POWER && edit_band!=status.selected_band) { editing=0; return; }
        if(radio_get_ptt_status() && (position==MENU_POS_BAND_MODE || position==MENU_POS_RADIO_PTT || position==MENU_POS_AMP_PTT || position==MENU_POS_MISC || position==MENU_POS_RADIO_POWER || position==MENU_POS_BAND_POWER || position==MENU_POS_RX_PREAMP)) return;
        editing=0;
        switch(position) {
        case MENU_POS_BAND_MODE:
            menu_write_value(position,choice ? BAND_CHANGE_MODE_AUTO : BAND_CHANGE_MODE_MANUAL); break;
        case MENU_POS_RADIO_PTT: case MENU_POS_AMP_PTT: menu_write_value(position,!choice); break;
        case MENU_POS_MISC: forceHardReset(); break;
        case MENU_POS_RADIO_POWER: menu_write_value(position,!choice); break;
        case MENU_POS_BAND_POWER: case MENU_POS_RX_PREAMP: menu_write_value(position,choice); break;
        default: break;
        }
    } else if(position==MENU_POS_SHOW_ERRORS) {
        menu_clear_errors();
    } else if(position==MENU_POS_BAND_MODE || position==MENU_POS_RADIO_PTT || position==MENU_POS_AMP_PTT ||
            position==MENU_POS_BACKLIGHT_LEVEL || position==MENU_POS_MISC || position==MENU_POS_SHOW_POWERMETER_ADDR || position==MENU_POS_RADIO_POWER ||
            (position==MENU_POS_BAND_POWER && band_valid()) ||
            (position==MENU_POS_RX_PREAMP && radio_interface_rx_preamp_available()) ||
            (position==MENU_POS_ANT_STATUS && band_valid())) {
        edit_band=status.selected_band;
        choice=position==MENU_POS_BAND_POWER ? eeprom_get_band_power(edit_band) : current_choice(); editing=1;
    }
}
void menu_action(unsigned char action)
{
    if(action==MENU_SCROLL_UP || action==MENU_SCROLL_DOWN) scroll(action==MENU_SCROLL_UP);
    else if(action==MENU_BUTTON_PRESSED) press();
    else return;
    display_handler_repaint();
}
