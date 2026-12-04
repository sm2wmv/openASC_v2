#include "front_panel/display_handler.h"
#include "front_panel/antenna_ctrl.h"
#include "front_panel/sub_menu.h"
#include "front_panel/view_model.h"
#include "event_queue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct_status status;
struct_runtime_settings runtime_settings;
uint8_t OCR1CH, OCR1CL;
static uint8_t meter, ready=1, fail_frame, submenu;
static uint16_t rx_slots=1;
static unsigned menus, writes, frames, clocks, recoveries;
static char antenna[ANTENNA_TEXT_SIZE]; /* Deliberately not NUL terminated. */
unsigned char powermeter_bar_percent(unsigned int power, unsigned char reflected) { (void)power; (void)reflected; return 100; }
unsigned char powermeter_is_active(void) { return meter; }
unsigned int powermeter_get_fwd_power(void) { return 65535; }
unsigned int powermeter_get_ref_power(void) { return 65535; }
unsigned int powermeter_get_vswr(void) { return 65535; }
unsigned char radio_get_ptt_status(void) { return meter; }
unsigned char restart_requested(void) { return 0; }
unsigned char sequencer_inputs_held(void) { return 0; }
unsigned char sub_menu_get_type(unsigned char index) { assert(index<4); return submenu; }
unsigned char sub_menu_get_current_pos(unsigned char index) { assert(index<4); return 0; }
unsigned char *sub_menu_get_text(unsigned char index,unsigned char pos) { assert(index<4 && pos==0); return (unsigned char *)"WWWWWWWWWW"; }
char *antenna_ctrl_get_antenna_text(unsigned char index) { assert(index<4); return antenna; }
unsigned char antenna_ctrl_get_flags(unsigned char index) { assert(index<4); return (1u<<ANTENNA_IN_USE_FLAG); }
unsigned int antenna_ctrl_get_direction(unsigned char index) { assert(index<4); return 65535; }
unsigned char antenna_ctrl_get_rx_antenna_count(void) { return 1; }
unsigned char antenna_ctrl_rx_exists(unsigned char selection)
{ return selection && selection<=12 && (rx_slots&(1u<<(selection-1u)))!=0; }
char *antenna_ctrl_get_rx_antenna_name(unsigned char index)
{ assert(index==0 || index==11); return index==11 ? "LastRX" : "WWWWWWWWWWWWW"; }
unsigned char menu_curr_pos(void) { return 0; }
void menu_show(unsigned char pos) { assert(pos==0); ++menus; glcd_set_byte(0,0,(uint8_t)menus); glcd_update_all(); }
void ds1307_read(void) { ++clocks; }
unsigned char ds1307_get_hours(void) { return 255; }
unsigned char ds1307_get_minutes(void) { return 255; }
unsigned char ds1307_get_seconds(void) { return 255; }
unsigned char glcd_is_ready(void) { return ready; }
void glcd_recover(void) { ready=1; ++recoveries; }
void glcd_set_address(unsigned char x,unsigned char page) { assert(x<128 && page<8); }
void glcd_data_write(unsigned char value) { (void)value; ++writes; if (fail_frame) ready=0; }
void glcd_ethernet_send_disp(void) { ++frames; }

static void check(unsigned expected)
{
    display_handler_tick();
    assert(display_handler_get_view()==expected);
}
static unsigned char rx_label_visible(void)
{
    unsigned x;
    for(x=0;x<128;++x) if(glcd_framebuffer()[7*128+x]&0xfcu) return 1;
    return 0;
}
int main(void)
{
    unsigned n;
    memset(antenna,'W',sizeof antenna);
    event_queue_init();
    check(UI_VIEW_LOGO);
    status.selected_band=1; status.selected_ant=15;
    check(UI_VIEW_ANTENNAS);
    /* A sole antenna in slot 12 must be shown; an empty slot must stay blank. */
    rx_slots=1u<<11; status.selected_rx_antenna=12;
    status.function_status=1u<<FUNC_STATUS_RXANT;
    display_handler_repaint(); check(UI_VIEW_ANTENNAS); assert(rx_label_visible());
    status.selected_rx_antenna=1;
    display_handler_repaint(); check(UI_VIEW_ANTENNAS); assert(!rx_label_visible());
    status.selected_rx_antenna=13;
    display_handler_repaint(); check(UI_VIEW_ANTENNAS); assert(!rx_label_visible());
    status.selected_rx_antenna=0; rx_slots=1;
    status.function_status=(1u<<FUNC_STATUS_MENU_ACTIVE);
    check(UI_VIEW_MENU); assert(menus==1);
    meter=1;
    display_handler_new_view_powermeter();
    for (n=0;n<100;++n) { display_handler_powermeter_text_tick(); display_handler_powermeter_bargraph_tick(); check(UI_VIEW_MENU); }
    assert(menus==1); /* Background meter updates do not redraw a static menu. */
    display_handler_repaint(); check(UI_VIEW_MENU); assert(menus==2);
    display_handler_enable_screensaver(); check(UI_VIEW_MENU); assert(!display_handler_screensaver_mode());
    meter=0; display_handler_prev_view(); check(UI_VIEW_MENU); assert(menus==3);
    meter=1; status.function_status=0; display_handler_prev_view(); check(UI_VIEW_POWERMETER);
    status.function_status=(1u<<FUNC_STATUS_ROTATE); status.antenna_to_rotate=1;
    status.new_beamheading=65535; check(UI_VIEW_ROTATOR);
    meter=0; display_handler_prev_view(); check(UI_VIEW_ROTATOR);
    submenu=SUBMENU_STACK; status.function_status|=(1u<<FUNC_STATUS_SUBMENU);
    status.knob_function=KNOB_FUNCTION_SET_SUBMENU; check(UI_VIEW_SUBMENU);
    status.function_status=0; display_handler_enable_screensaver(); check(UI_VIEW_SCREENSAVER); assert(clocks==0);
    {
        FILE *capture=fopen("build/tests/screensaver.pbm","wb");
        unsigned x,y,b;
        assert(capture);
        fputs("P4\n128 64\n",capture);
        for(y=0;y<64;++y) for(x=0;x<128;x+=8) {
            unsigned char byte=0;
            for(b=0;b<8;++b) byte|=((glcd_framebuffer()[y/8*128+x+b]>>(y%8))&1u)<<(7-b);
            fputc(byte,capture);
        }
        fclose(capture);
    }
    n=frames;
    event_queue_advance(1000); check(UI_VIEW_SCREENSAVER); assert(clocks==0 && frames==n);
    display_handler_disable_screensaver(); check(UI_VIEW_ANTENNAS);
    n=frames; event_queue_advance(1000); check(UI_VIEW_ANTENNAS); assert(frames==n);
    fail_frame=1; display_handler_repaint(); check(UI_VIEW_ANTENNAS);
    fail_frame=0; n=frames;
    for (n=0;n<100;++n) display_handler_tick();
    assert(!recoveries);
    event_queue_advance(1000); check(UI_VIEW_ANTENNAS); assert(recoveries==1);
    display_handler_set_backlight(255); assert(OCR1CL==255);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_SHUTDOWN); check(UI_VIEW_SHUTDOWN);
    status.function_status=(1u<<FUNC_STATUS_MENU_ACTIVE); check(UI_VIEW_SHUTDOWN);
    assert(writes==frames*1024); /* One physical commit per rendered frame. */
    puts("Display integration: actual renderer preserves open menus across PTT, wake, invalid strings and LCD failure");
    return 0;
}
