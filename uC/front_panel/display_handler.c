/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 * Foreground view controller and bounded renderers for openASC v2.
 */
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include "display_handler.h"
#include "view_model.h"
#include "fonts.h"
#include "ks0108.h"
#include "antenna_ctrl.h"
#include "radio_interface.h"
#include "sub_menu.h"
#include "powermeter.h"
#include "menu.h"
#include "shutdown.h"
#include "sequencer.h"
#include "../event_queue.h"

static view_model views = { UI_VIEW_LOGO, UI_VIEW_COUNT, UI_VIEW_COUNT, 1 };
static unsigned char sleeping, configuring, shutting_down;
static uint32_t lcd_retry;
static char status_text[25];
static uint8_t meter_due,meter_width[3],ptt_message_blocked;
static struct { uint16_t fwd,ref,vswr; uint8_t fwd_bar,ref_bar,fwd_peak,ref_peak; } meter_drawn;
enum { METER_TEXT=1, METER_BARS=2 };

static unsigned char bounded_length(const char *text, unsigned char limit)
{
    unsigned char n = 0;
    if (text) while (n < limit && text[n]) ++n;
    return n;
}

static void update_context(void)
{
    unsigned char c = 0, focus = UI_VIEW_ANTENNAS, blocked;
    if (status.selected_band >= 1 && status.selected_band <= BAND_MAX) c |= UI_VIEW_HAS_BAND;
    if (powermeter_is_active()) c |= UI_VIEW_METER_ACTIVE;
    if (status.function_status & (1u << FUNC_STATUS_MENU_ACTIVE)) c |= UI_VIEW_MENU_ACTIVE;
    if ((status.function_status & (1u << FUNC_STATUS_ROTATE)) &&
        !(status.function_status & (1u << FUNC_STATUS_SELECT_ANT_ROTATE)) &&
        status.antenna_to_rotate >= 1 && status.antenna_to_rotate <= 4) c |= UI_VIEW_ROTATOR_ACTIVE;
    if ((status.function_status & (1u << FUNC_STATUS_SUBMENU)) &&
        status.sub_menu_antenna_index < 4 &&
        sub_menu_get_combination_count(status.sub_menu_antenna_index)) c |= UI_VIEW_SUBMENU_ACTIVE;
    if (status.knob_function == KNOB_FUNCTION_SET_SUBMENU) focus = UI_VIEW_SUBMENU;
    else if (status.knob_function == KNOB_FUNCTION_SET_HEADING) focus = UI_VIEW_ROTATOR;
    if (sleeping) c |= UI_VIEW_SLEEPING;
    if (configuring || setup_requested()) c |= UI_VIEW_CONFIGURING;
    blocked=(c & UI_VIEW_MENU_ACTIVE) && radio_get_ptt_status();
    if (shutting_down || (status.function_status & (1u << FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) {
        blocked=(restart_requested() || setup_requested()) && (sequencer_inputs_held() || radio_get_ptt_status());
        if(!setup_requested()) c |= UI_VIEW_SHUTTING_DOWN;
    }
    /* The final sequencer tail can release after the radio-PTT repaint. Refresh
     * the menu/restart prompt on that edge without redrawing on every poll. */
    if(blocked!=ptt_message_blocked) { ptt_message_blocked=blocked; view_model_invalidate(&views); }
    view_model_update(&views, c, focus);
}

unsigned char display_handler_calculate_width(char *text, unsigned char font, unsigned char length)
{ return glcd_text_width(text, font, length); }

void display_handler_text_right_adjust(unsigned char x, unsigned char y, char *text,
                                       unsigned char length, unsigned char font)
{
    unsigned char width = glcd_text_width(text, font, length);
    if (x > 128) x = 128;
    glcd_text(width < x ? x - width : 0, y, font, text, length);
}

void display_handler_text_center_adjust(unsigned char y, char *text, unsigned char length, unsigned char font)
{
    unsigned char width = glcd_text_width(text, font, length);
    glcd_text((128u - width) / 2u, y, font, text, length);
}

/* Copy one fixed label at a time for the RAM-based alignment and text APIs. */
static void centered_P(uint8_t y, PGM_P label, uint8_t font)
{
    char text[12];
    size_t length = strlen_P(label);
    if (length >= sizeof text) return;
    memcpy_P(text, label, length + 1);
    display_handler_text_center_adjust(y, text, length, font);
}

void display_handler_set_backlight(unsigned char value)
{
    if (value > 100) value = 100;
    OCR1CH = 0;
    OCR1CL = ((unsigned int)value * 255u + 50u) / 100u;
}

unsigned char display_handler_screensaver_mode(void) { return sleeping; }
void display_handler_disable_screensaver(void) { sleeping = 0; display_handler_repaint(); }
void display_handler_enable_screensaver(void)
{
    if (status.function_status & (1u << FUNC_STATUS_MENU_ACTIVE)) return;
    sleeping = 1;
    display_handler_repaint();
}

/* No self-scheduling event or independent drawing can race a wake/menu change. */
void display_handler_update_screensaver(void)
{
    if (sleeping) display_handler_repaint();
}

static void bar(unsigned char percent, unsigned char peak, unsigned char width, unsigned char page)
{
    unsigned char x, fill,marker;
    if (percent > 100) percent = 100;
    if (peak > 100) peak = 100;
    fill = (unsigned int)percent * width / 100u;
    marker = peak ? ((unsigned int)peak * (width-4u) / 100u) : 0;
    for (x = 0; x < width; ++x)
        glcd_set_byte(3u + x, page, (x < fill && x % 5u ? 0xff : 0) |
            (peak && x>=marker && x<marker+4u ? 0xff : 0));
}
void display_handler_show_bargraph_fwd(unsigned char percent) { bar(percent, 0, 122, 2); }
/* Leave the right-hand field wide enough for the largest VSWR value. */
void display_handler_show_bargraph_ref(unsigned char percent) { bar(percent, 0, 74, 6); }
void display_handler_show_powermeter_bargraph(unsigned int fwd, unsigned int ref)
{
    display_handler_show_bargraph_fwd(powermeter_bar_percent(fwd, 0));
    display_handler_show_bargraph_ref(powermeter_bar_percent(ref, 1));
}

static void meter_number(uint8_t index,uint16_t value)
{
    char text[12];
    uint8_t width,clear_width,font=index ? FONT_SEVEN_DOT : FONT_NINE_DOT;
    uint8_t x=index==1 ? 80 : 125,y=index==0 ? 3 : (index==1 ? 34 : 47);
    if(index==0) snprintf_P(text,sizeof text,PSTR("%5uW"),value);
    else if(index==1) snprintf_P(text,sizeof text,PSTR("%3uW"),value);
    else if(value) snprintf_P(text,sizeof text,PSTR("%u.%02u:1"),value/100u,value%100u);
    else text[0]=0;
    width=glcd_text_width(text,font,strlen(text));
    clear_width=width>meter_width[index] ? width : meter_width[index];
    glcd_clear_area(clear_width<x ? x-clear_width : 0,x,y,y+pgm_read_byte(&fonts[font].glyph_height));
    display_handler_text_right_adjust(x,y,text,strlen(text),font);
    meter_width[index]=width;
}
void display_handler_show_powermeter_text(unsigned int fwd, unsigned int ref, unsigned int vswr)
{
    meter_number(0,fwd); meter_number(1,ref); meter_number(2,vswr);
}
void display_handler_show_powermeter(void)
{
    char label[4];
    glcd_rectangle(0, 0, 28, 128);
    glcd_rectangle(0, 32, 28, 128);
    memcpy_P(label, PSTR("FWD:"), sizeof label);
    glcd_text(3, 3, FONT_NINE_DOT, label, sizeof label);
    memcpy_P(label, PSTR("REF:"), sizeof label);
    glcd_text(3, 34, FONT_NINE_DOT, label, sizeof label);
    memcpy_P(label, PSTR("VSWR"), sizeof label);
    display_handler_text_right_adjust(125, 34, label, sizeof label, FONT_NINE_DOT);
    meter_drawn.fwd=powermeter_get_text_power(0); meter_drawn.ref=powermeter_get_text_power(1); meter_drawn.vswr=powermeter_get_vswr();
    meter_drawn.fwd_bar=powermeter_get_bar_percent(0);
    meter_drawn.ref_bar=powermeter_get_bar_percent(1);
    meter_drawn.fwd_peak=powermeter_get_peak_percent(0); meter_drawn.ref_peak=powermeter_get_peak_percent(1);
    memset(meter_width,0,sizeof meter_width);
    bar(meter_drawn.fwd_bar,meter_drawn.fwd_peak,122,2); bar(meter_drawn.ref_bar,meter_drawn.ref_peak,74,6);
    display_handler_show_powermeter_text(meter_drawn.fwd,meter_drawn.ref,meter_drawn.vswr);
}

static void update_meter(void)
{
    glcd_begin_partial_frame();
    if(meter_due&METER_BARS) {
        uint8_t fwd_bar=powermeter_get_bar_percent(0),ref_bar=powermeter_get_bar_percent(1);
        uint8_t fwd_peak=powermeter_get_peak_percent(0),ref_peak=powermeter_get_peak_percent(1);
        if(fwd_bar!=meter_drawn.fwd_bar || fwd_peak!=meter_drawn.fwd_peak) bar(fwd_bar,fwd_peak,122,2);
        if(ref_bar!=meter_drawn.ref_bar || ref_peak!=meter_drawn.ref_peak) bar(ref_bar,ref_peak,74,6);
        meter_drawn.fwd_bar=fwd_bar; meter_drawn.ref_bar=ref_bar;
        meter_drawn.fwd_peak=fwd_peak; meter_drawn.ref_peak=ref_peak;
    }
    if(meter_due&METER_TEXT) {
        uint16_t vswr=powermeter_get_vswr();
        uint16_t fwd=powermeter_get_text_power(0),ref=powermeter_get_text_power(1);
        if(fwd!=meter_drawn.fwd) meter_number(0,fwd);
        if(ref!=meter_drawn.ref) meter_number(1,ref);
        if(vswr!=meter_drawn.vswr) meter_number(2,vswr);
        meter_drawn.fwd=fwd; meter_drawn.ref=ref; meter_drawn.vswr=vswr;
    }
    glcd_end_frame();
}

void display_handler_setup_view(void)
{
    centered_P(10, PSTR("Setup"), FONT_FIFTEEN_DOT);
    if(setup_requested()) {
        if(sequencer_inputs_held() || radio_get_ptt_status())
            centered_P(30, PSTR("Release PTT"), FONT_FIFTEEN_DOT);
        else centered_P(30, PSTR("Preparing"), FONT_FIFTEEN_DOT);
    } else centered_P(30, PSTR("in progress"), FONT_FIFTEEN_DOT);
}
void display_handler_shutdown_view(void)
{
    uint8_t restart = restart_requested();
    centered_P(10, restart ? PSTR("Restart") : PSTR("Shutdown"), FONT_FIFTEEN_DOT);
    centered_P(30, restart && sequencer_inputs_held() ? PSTR("Release PTT") : PSTR("in progress"), FONT_FIFTEEN_DOT);
}

static unsigned char antenna_label(unsigned char index, char *text)
{
    unsigned char n = bounded_length(antenna_ctrl_get_antenna_text(index), ANTENNA_TEXT_SIZE);
    unsigned char used = antenna_ctrl_get_flags(index) & (1u << ANTENNA_IN_USE_FLAG);
    unsigned char offset = used ? 1 : 0;
    if (used) text[0] = '(';
    memcpy(text + offset, antenna_ctrl_get_antenna_text(index), n);
    if (used) text[offset + n++] = ')';
    text[offset + n] = 0;
    return offset + n;
}

void display_handler_antennas(unsigned char band)
{
    unsigned char i;
    char text[ANTENNA_TEXT_SIZE + 3];
    if (!band || band > BAND_MAX) return;
    for (i = 0; i < 4; ++i) {
        unsigned char n = antenna_label(i, text);
        unsigned char width = glcd_text_width(text, FONT_NINE_DOT, n);
        glcd_text(0, i * 14u, FONT_NINE_DOT, text, n);
        if (width && (runtime_settings.antenna_disabled[band - 1] & (1u << i)))
            glcd_line(0, width - 1u, i * 14u + 5u);
    }
}

void display_handler_show_rx_ant(unsigned char index)
{
    char text[RX_ANTENNA_NAME_LENGTH + 5];
    unsigned char n;
    if (!antenna_ctrl_rx_exists(index)) return;
    n = bounded_length(antenna_ctrl_get_rx_antenna_name(index - 1), RX_ANTENNA_NAME_LENGTH);
    memcpy_P(text, PSTR("RX: "), 4);
    memcpy(text + 4, antenna_ctrl_get_rx_antenna_name(index - 1), n);
    text[n + 4] = 0;
    glcd_text(0, 58, FONT_SIX_DOT, text, n + 4);
}

static void invert_antenna(unsigned char index)
{
    char text[ANTENNA_TEXT_SIZE + 3];
    unsigned char n = antenna_label(index, text);
    unsigned char width = glcd_text_width(text, FONT_NINE_DOT, n);
    if (width) glcd_invert_area(0, width - 1u, index * 14u, index * 14u + DISPLAY_TEXT_ANT_HEIGHT);
}

void display_handler_rotator_directions(unsigned char band)
{
    unsigned char i;
    char text[16];
    (void)band;
    for (i = 0; i < 4; ++i) {
        if (antenna_ctrl_get_flags(i) & (1u << ANTENNA_ROTATOR_FLAG)) {
            snprintf_P(text, sizeof(text), PSTR("%3u deg"), antenna_ctrl_get_direction(i));
            display_handler_text_right_adjust(128, i * 14u + 1u, text, strlen(text), FONT_SEVEN_DOT);
        } else if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY) {
            char *name = (char *)sub_menu_get_text(i, sub_menu_get_current_pos(i));
            unsigned char n = bounded_length(name, SUB_MENU_ARRAY_NAME_SIZE);
            memcpy_P(text, PSTR("Dir "), 4); memcpy(text + 4, name, n); text[n + 4] = 0;
            display_handler_text_right_adjust(128, i * 14u + 1u, text, n + 4, FONT_SEVEN_DOT);
        }
    }
}

void display_handler_status_field_text(unsigned char length, char *text)
{ display_handler_text_right_adjust(128, 58, text, length, FONT_SIX_DOT); }

void display_handler_update_antennas(unsigned char band, unsigned char antenna)
{
    unsigned char i;
    display_handler_antennas(band);
    display_handler_rotator_directions(band);
    glcd_line(0, 127, 55);
    /* In TX/RX mode, a zero RX mask really means no receiving antenna. */
    if (status.txrx_mode && !(radio_get_ptt_status() & (1u << RADIO_FLAG_RADIO_PTT))) antenna >>= 4;
    for (i = 0; i < 4; ++i) if (antenna & (1u << i)) invert_antenna(i);
    if (status.function_status & (1u << FUNC_STATUS_RXANT)) display_handler_show_rx_ant(status.selected_rx_antenna);
    display_handler_status_field_text(strlen(status_text), status_text);
}

void display_handler_show_sub_menu(unsigned char index, unsigned char type)
{
    char *text;
    unsigned char limit;
    if (index >= 4 || (type != SUBMENU_VERT_ARRAY && type != SUBMENU_STACK)) return;
    text = antenna_ctrl_get_antenna_text(index);
    display_handler_text_center_adjust(3, text, bounded_length(text, ANTENNA_TEXT_SIZE), FONT_NINE_DOT);
    if (type == SUBMENU_VERT_ARRAY) {
        centered_P(19, PSTR("Direction"), FONT_NINE_DOT);
        limit = SUB_MENU_ARRAY_NAME_SIZE;
    } else {
        centered_P(19, PSTR("combination"), FONT_NINE_DOT);
        limit = SUB_MENU_STACK_NAME_SIZE;
    }
    text = (char *)sub_menu_get_text(index, sub_menu_get_current_pos(index));
    display_handler_text_center_adjust(38, text, bounded_length(text, limit), FONT_FIFTEEN_DOT);
    if (status.function_status & (1u << FUNC_STATUS_RXANT)) display_handler_show_rx_ant(status.selected_rx_antenna);
}

void display_handler_show_set_heading(unsigned int heading)
{
    char text[8];
    centered_P(0, PSTR("Heading"), FONT_FIFTEEN_DOT);
    snprintf_P(text, sizeof(text), PSTR("%u"), heading);
    display_handler_text_center_adjust(20, text, strlen(text), FONT_MT1);
}

void display_handler_tick(void)
{
    unsigned char view,was_ready;
    uint32_t now = event_queue_time();
    update_context();
    if (!glcd_is_ready()) {
        if ((uint32_t)(now-lcd_retry)>=1000u) {
            lcd_retry=now; glcd_recover();
            if(glcd_is_ready()) view_model_invalidate(&views); /* Reset erased the LCD RAM. */
        }
    }
    was_ready=glcd_is_ready();
    if (!view_model_begin(&views, &view)) {
        if(views.desired==UI_VIEW_POWERMETER && meter_due) update_meter();
        meter_due=0;
        if(was_ready && !glcd_is_ready()) lcd_retry=now;
        return;
    }
    glcd_begin_frame();
    glcd_clear();
    switch (view) {
    case UI_VIEW_LOGO: glcd_print_picture(); break;
    case UI_VIEW_ANTENNAS: display_handler_update_antennas(status.selected_band, status.selected_ant); break;
    case UI_VIEW_POWERMETER: display_handler_show_powermeter(); break;
    case UI_VIEW_SUBMENU: display_handler_show_sub_menu(status.sub_menu_antenna_index, sub_menu_get_type(status.sub_menu_antenna_index)); break;
    case UI_VIEW_ROTATOR: display_handler_show_set_heading(status.new_beamheading); break;
    case UI_VIEW_MENU: menu_show(menu_curr_pos()); break;
    case UI_VIEW_SHUTDOWN: display_handler_shutdown_view(); break;
    case UI_VIEW_CONFIG: display_handler_setup_view(); break;
    case UI_VIEW_SCREENSAVER: glcd_print_picture(); break;
    default: break;
    }
    glcd_end_frame();
    /* A failed physical LCD must not freeze the framebuffer/remote display. */
    view_model_finish(&views, 1);
    meter_due=0;
    if (was_ready && !glcd_is_ready()) lcd_retry = now;
}

void display_handler_new_view(unsigned int view)
{
    if (view >= UI_VIEW_COUNT) return;
    if (view == UI_VIEW_CONFIG) configuring = 1;
    else if (view == UI_VIEW_LOGO || view == UI_VIEW_ANTENNAS) configuring = 0;
    if (view == UI_VIEW_SHUTDOWN) shutting_down = 1;
    if (view == UI_VIEW_SCREENSAVER) display_handler_enable_screensaver();
    display_handler_repaint();
}
void display_handler_repaint(void) { view_model_invalidate(&views); }
void display_handler_prev_view(void) { update_context(); display_handler_repaint(); }
unsigned int display_handler_get_view(void) { update_context(); return views.desired; }
void display_handler_new_view_powermeter(void)
{
    update_context();
}

void display_handler_set_status_field_text_P(unsigned char length, const char *data)
{
    if (!data) return;
    if (length > 24) length = 24;
    if(!status_text[length] && !memcmp_P(status_text,data,length)) return;
    strncpy_P(status_text, data, length); status_text[length] = 0;
    if(display_handler_get_view()==UI_VIEW_ANTENNAS) display_handler_repaint();
}
void display_handler_set_status_field_text(unsigned char length, char *data)
{
    if (!data) return;
    if (length > 24) length = 24;
    if(!status_text[length] && !memcmp(status_text,data,length)) return;
    memcpy(status_text, data, length); status_text[length] = 0;
    if(display_handler_get_view()==UI_VIEW_ANTENNAS) display_handler_repaint();
}
void display_handler_powermeter_bargraph_tick(void)
{
    update_context();
    if (views.desired == UI_VIEW_POWERMETER) meter_due|=METER_BARS;
}
void display_handler_powermeter_text_tick(void)
{
    update_context();
    if(views.desired==UI_VIEW_POWERMETER) meter_due|=METER_TEXT;
}
