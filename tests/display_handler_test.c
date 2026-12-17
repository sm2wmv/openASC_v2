#include "front_panel/display_handler.h"
#include "front_panel/antenna_ctrl.h"
#include "front_panel/sub_menu.h"
#include "front_panel/view_model.h"
#include "front_panel/powermeter.h"
#include "event_queue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct_status status;
struct_runtime_settings runtime_settings;
uint8_t OCR1CH, OCR1CL;
static uint8_t meter, ready=1, fail_frame, fail_recovery, submenu,restarting,held,setup_pending;
static uint16_t rx_slots=1;
static uint16_t fwd=65535,ref=65535,vswr=65535,scale=100;
static unsigned menus, writes, frames, clocks, recoveries,lcd_x,lcd_page;
static uint8_t physical[1024];
static char antenna[ANTENNA_TEXT_SIZE]; /* Deliberately not NUL terminated. */
static void sample(void)
{ powermeter_update_values(fwd,ref,vswr,scale==1000 ? PICKUP_TYPE_1000W : PICKUP_TYPE_150W); }
unsigned char radio_get_ptt_status(void) { return meter; }
unsigned char restart_requested(void) { return restarting; }
unsigned char setup_requested(void) { return setup_pending; }
unsigned char sequencer_inputs_held(void) { return held; }
unsigned char sub_menu_get_type(unsigned char index) { assert(index<4); return submenu; }
unsigned char sub_menu_get_combination_count(unsigned char index) { assert(index<4); return submenu ? 1 : 0; }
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
void glcd_recover(void) { ready=!fail_recovery; memset(physical,0,sizeof physical); ++recoveries; }
void glcd_set_address(unsigned char x,unsigned char page) { assert(x<128 && page<8); lcd_x=x; lcd_page=page; }
void glcd_data_write(unsigned char value)
{
    if(!ready) return;
    ++writes;
    if(fail_frame) { ready=0; return; }
    assert(lcd_x<128 && lcd_page<8); physical[lcd_page*128+lcd_x++]=value;
}
void glcd_ethernet_send_disp(void) { ++frames; }

static void check(unsigned expected)
{
    powermeter_set_active(meter);
    display_handler_tick();
    assert(display_handler_get_view()==expected);
    if(ready) assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
}
static void capture(const char *path)
{
    FILE *file=fopen(path,"wb");
    unsigned x,y,b;
    assert(file); fputs("P4\n128 64\n",file);
    for(y=0;y<64;++y) for(x=0;x<128;x+=8) {
        unsigned char byte=0;
        for(b=0;b<8;++b) byte|=((glcd_framebuffer()[y/8*128+x+b]>>(y%8))&1u)<<(7-b);
        fputc(byte,file);
    }
    fclose(file);
}
static void meter_updates(void)
{
    uint8_t previous[1024];
    unsigned before,n,bar_writes,text_writes;
    powermeter_set_peak_hold(0,0);
    fwd=250; ref=50; vswr=120; scale=1000; sample();
    display_handler_repaint(); check(UI_VIEW_POWERMETER);
    memcpy(previous,glcd_framebuffer(),sizeof previous);
    before=writes; fwd=500; sample();
    display_handler_powermeter_bargraph_tick(); check(UI_VIEW_POWERMETER);
    bar_writes=writes-before; assert(bar_writes && bar_writes<=61);
    assert(!memcmp(previous,glcd_framebuffer(),256)); /* Text rate is independent. */
    memcpy(previous,glcd_framebuffer(),sizeof previous);
    before=writes; display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
    text_writes=writes-before; assert(text_writes && text_writes<128);
    assert(!memcmp(previous+256,glcd_framebuffer()+256,128));
    before=writes; n=frames;
    display_handler_powermeter_text_tick(); display_handler_powermeter_bargraph_tick(); check(UI_VIEW_POWERMETER);
    assert(writes==before && frames==n); /* Identical readings do no LCD/network work. */
    capture("build/tests/powermeter-partial.pbm");
    /* Compare incremental pixels with an independent full-render path for
     * increasing/decreasing lengths, zero/maximum readings and live scales. */
    for(n=0;n<40;++n) {
        fwd=n%4==0 ? 65535 : (uint16_t)(n*17u);
        ref=n%3==0 ? 0 : (uint16_t)(n*5u);
        vswr=n%5==0 ? 0 : (n%2 ? 65535 : 120);
        scale=n%3 ? 100 : 1000;
        sample();
        display_handler_powermeter_text_tick(); display_handler_powermeter_bargraph_tick(); check(UI_VIEW_POWERMETER);
        memcpy(previous,glcd_framebuffer(),sizeof previous);
        before=writes; display_handler_repaint(); check(UI_VIEW_POWERMETER);
        assert(writes-before==1024 && !memcmp(previous,glcd_framebuffer(),sizeof previous));
    }
    fwd=ref=vswr=65535;
    sample();
    display_handler_powermeter_text_tick(); display_handler_powermeter_bargraph_tick(); check(UI_VIEW_POWERMETER);
    capture("build/tests/powermeter-maximum.pbm");
    printf("Display writes: representative bar update %u bytes, text update %u bytes, unchanged readings 0 bytes (full frame 1024)\n",bar_writes,text_writes);
}
static void meter_peaks(void)
{
    uint8_t before[1024];
    unsigned x,previous_writes;
    powermeter_reset_values(); powermeter_set_peak_hold(5,10);
    scale=1000; fwd=800; ref=100; vswr=150; sample();
    fwd=200; ref=20; vswr=110; sample(); /* A peak between frames must still appear. */
    display_handler_repaint(); check(UI_VIEW_POWERMETER);
    assert(powermeter_get_text_power(0)==800 && powermeter_get_fwd_power()==200);
    for(x=3+94;x<3+98;++x) assert(glcd_framebuffer()[256+x]==0xff); /* Full-height 4x8 peak bar. */
    capture("build/tests/powermeter-peak-hold.pbm");
    memcpy(before,glcd_framebuffer(),sizeof before);
    event_queue_advance(500); display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
    assert(memcmp(before,glcd_framebuffer(),256));
    assert(!memcmp(before+256,glcd_framebuffer()+256,128)); /* Marker still held. */
    event_queue_advance(500); display_handler_powermeter_bargraph_tick(); check(UI_VIEW_POWERMETER);
    for(x=3+94;x<3+98;++x) assert(!glcd_framebuffer()[256+x]); /* Old peak bar is erased. */
    memcpy(before,glcd_framebuffer(),sizeof before);
    display_handler_repaint(); check(UI_VIEW_POWERMETER);
    assert(!memcmp(before,glcd_framebuffer(),sizeof before));
    previous_writes=writes;
    display_handler_powermeter_bargraph_tick(); display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
    assert(writes==previous_writes);
    /* Zero/full scale and changing peak locations have identical full/partial pixels. */
    for(x=0;x<40;++x) {
        fwd=x%3 ? x*29u : 0; ref=x*7u; sample();
        event_queue_advance(125);
        display_handler_powermeter_bargraph_tick(); display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
        memcpy(before,glcd_framebuffer(),sizeof before);
        display_handler_repaint(); check(UI_VIEW_POWERMETER); assert(!memcmp(before,glcd_framebuffer(),sizeof before));
    }
}
static void meter_averages(void)
{
    uint8_t before[1024];
    unsigned x,previous_writes;
    powermeter_reset_values(); powermeter_set_bar_samples(4); powermeter_set_peak_hold(5,10);
    scale=1000; fwd=ref=0; vswr=100;
    for(x=0;x<3;++x) sample();
    fwd=800; ref=100; vswr=220; sample();
    display_handler_repaint(); check(UI_VIEW_POWERMETER);
    assert(powermeter_get_bar_percent(0)==20 && powermeter_get_text_power(0)==800);
    for(x=3+24;x<3+94;++x) assert(!glcd_framebuffer()[256+x]);
    for(x=3+94;x<3+98;++x) assert(glcd_framebuffer()[256+x]==0xff);
    /* Samples arriving while a menu owns the LCD must still enter the average. */
    status.function_status=(1u<<FUNC_STATUS_MENU_ACTIVE); check(UI_VIEW_MENU);
    fwd=400; ref=40; sample(); fwd=200; ref=20; sample();
    display_handler_powermeter_bargraph_tick(); check(UI_VIEW_MENU);
    status.function_status=0; display_handler_prev_view(); check(UI_VIEW_POWERMETER);
    assert(powermeter_get_bar_percent(0)==35 && powermeter_get_peak_percent(0)==80);
    for(x=0;x<64;++x) {
        if(x==32) powermeter_set_bar_samples(16);
        fwd=x%3 ? x*29u : 0; ref=x*7u; sample();
        event_queue_advance(125);
        display_handler_powermeter_bargraph_tick(); display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
        memcpy(before,glcd_framebuffer(),sizeof before);
        display_handler_repaint(); check(UI_VIEW_POWERMETER); assert(!memcmp(before,glcd_framebuffer(),sizeof before));
        previous_writes=writes;
        display_handler_powermeter_bargraph_tick(); display_handler_powermeter_text_tick(); check(UI_VIEW_POWERMETER);
        assert(writes==previous_writes); /* Redraws neither resample nor rewrite unchanged pixels. */
    }
    powermeter_set_bar_samples(1);
}
static unsigned char rx_label_visible(void)
{
    unsigned x;
    for(x=0;x<128;++x) if(glcd_framebuffer()[7*128+x]&0xfcu) return 1;
    return 0;
}
static void antenna_selection(void)
{
    uint8_t none[1024],rx[1024],tx[1024];
    meter=0; status.function_status=0; status.txrx_mode=1; status.selected_ant=0;
    display_handler_repaint(); check(UI_VIEW_ANTENNAS); memcpy(none,glcd_framebuffer(),sizeof none);
    status.selected_ant=1; display_handler_repaint(); check(UI_VIEW_ANTENNAS);
    assert(!memcmp(none,glcd_framebuffer(),sizeof none)); /* RX mask zero means no inverted antenna. */
    status.selected_ant=0x21; display_handler_repaint(); check(UI_VIEW_ANTENNAS);
    memcpy(rx,glcd_framebuffer(),sizeof rx); assert(memcmp(none,rx,sizeof rx));
    status.txrx_mode=0; status.selected_ant=2; display_handler_repaint(); check(UI_VIEW_ANTENNAS);
    assert(!memcmp(rx,glcd_framebuffer(),sizeof rx));
    status.selected_ant=1; display_handler_repaint(); check(UI_VIEW_ANTENNAS); memcpy(tx,glcd_framebuffer(),sizeof tx);
    /* Render antennas during radio PTT (automatic meter can be disabled). */
    status.txrx_mode=1; status.selected_ant=0x21; meter=1;
    glcd_begin_frame(); glcd_clear(); display_handler_update_antennas(1,status.selected_ant); glcd_end_frame();
    assert(!memcmp(tx,glcd_framebuffer(),sizeof tx));
    meter=0; status.txrx_mode=0; display_handler_repaint();
}
static void focus_and_background(void)
{
    unsigned n;
    meter=0; submenu=SUBMENU_STACK; status.antenna_to_rotate=1; status.selected_rx_antenna=1;
    status.function_status=(1u<<FUNC_STATUS_SUBMENU)|(1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_RXANT);
    status.knob_function=KNOB_FUNCTION_SET_SUBMENU; check(UI_VIEW_SUBMENU);
    status.knob_function=KNOB_FUNCTION_SET_HEADING; check(UI_VIEW_ROTATOR);
    status.knob_function=KNOB_FUNCTION_RX_ANT; check(UI_VIEW_ANTENNAS); assert(rx_label_visible());
    status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE; check(UI_VIEW_MENU);
    meter=1; check(UI_VIEW_MENU);
    n=frames;
    display_handler_set_status_field_text(7,"Changed"); check(UI_VIEW_MENU); assert(frames==n);
    display_handler_set_status_field_text_P(4,"Next"); check(UI_VIEW_MENU); assert(frames==n);
    status.function_status&=~(1u<<FUNC_STATUS_MENU_ACTIVE); check(UI_VIEW_POWERMETER);
    n=frames; display_handler_set_status_field_text(5,"Later"); check(UI_VIEW_POWERMETER); assert(frames==n);
    meter=0; check(UI_VIEW_ANTENNAS);
    n=frames; display_handler_set_status_field_text(4,"Seen"); check(UI_VIEW_ANTENNAS); assert(frames==n+1);
    status.knob_function=KNOB_FUNCTION_SET_SUBMENU; check(UI_VIEW_SUBMENU);
    submenu=SUBMENU_NONE; check(UI_VIEW_ANTENNAS); /* Empty editor cannot claim the view. */
    submenu=SUBMENU_STACK; status.knob_function=KNOB_FUNCTION_SET_HEADING;
    status.function_status|=1u<<FUNC_STATUS_SELECT_ANT_ROTATE; status.antenna_to_rotate=0;
    check(UI_VIEW_ANTENNAS); /* Rotator chooser must show antennas, not a retained submenu. */
    status.function_status=0; status.knob_function=KNOB_FUNCTION_NONE;
}
int main(void)
{
    unsigned n;
    memset(antenna,'W',sizeof antenna);
    event_queue_init();
    powermeter_init(100,50);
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
    assert(menus==2); /* PTT changes its prompt once; meter ticks do not redraw it. */
    display_handler_repaint(); check(UI_VIEW_MENU); assert(menus==3);
    display_handler_enable_screensaver(); check(UI_VIEW_MENU); assert(!display_handler_screensaver_mode());
    meter=4; check(UI_VIEW_MENU); assert(menus==3); /* TX ACTIVE tail still blocks the edit. */
    meter=0; check(UI_VIEW_MENU); assert(menus==4); /* Last tail release repaints without input. */
    for(n=0;n<100;++n) check(UI_VIEW_MENU);
    assert(menus==4);
    meter=1; status.function_status=0; display_handler_prev_view(); check(UI_VIEW_POWERMETER);
    meter_updates();
    meter_peaks();
    meter_averages();
    antenna_selection(); focus_and_background();
    status.function_status=(1u<<FUNC_STATUS_ROTATE); status.antenna_to_rotate=1;
    status.knob_function=KNOB_FUNCTION_SET_HEADING;
    status.new_beamheading=65535; check(UI_VIEW_ROTATOR);
    meter=0; display_handler_prev_view(); check(UI_VIEW_ROTATOR);
    submenu=SUBMENU_STACK; status.function_status|=(1u<<FUNC_STATUS_SUBMENU);
    status.knob_function=KNOB_FUNCTION_SET_SUBMENU; check(UI_VIEW_SUBMENU);
    status.function_status=0; display_handler_enable_screensaver(); check(UI_VIEW_SCREENSAVER); assert(clocks==0);
    capture("build/tests/screensaver.pbm");
    n=frames;
    event_queue_advance(1000); check(UI_VIEW_SCREENSAVER); assert(clocks==0 && frames==n);
    display_handler_disable_screensaver(); check(UI_VIEW_ANTENNAS);
    n=frames; event_queue_advance(1000); check(UI_VIEW_ANTENNAS); assert(frames==n);
    display_handler_set_status_field_text(4,"Test"); check(UI_VIEW_ANTENNAS); assert(frames==n+1);
    display_handler_set_status_field_text_P(4,"Test"); check(UI_VIEW_ANTENNAS); assert(frames==n+1);
    display_handler_set_status_field_text(4,"Test"); check(UI_VIEW_ANTENNAS); assert(frames==n+1);
    fail_frame=1; display_handler_repaint(); check(UI_VIEW_ANTENNAS);
    fail_frame=0;
    for (n=0;n<100;++n) display_handler_tick();
    assert(!recoveries);
    fail_recovery=1; status.function_status=1u<<FUNC_STATUS_MENU_ACTIVE;
    {
        unsigned before=writes;
        n=frames; check(UI_VIEW_MENU); assert(frames==n+1 && writes==before);
        /* Software/remote display remains live while recovery keeps failing. */
        event_queue_advance(1000); check(UI_VIEW_MENU); assert(recoveries==1 && !ready);
        n=frames; display_handler_repaint(); check(UI_VIEW_MENU); assert(frames==n+1 && writes==before);
        fail_recovery=0; event_queue_advance(1000); check(UI_VIEW_MENU);
        assert(recoveries==2 && ready && writes==before+1024);
    }
    display_handler_set_backlight(255); assert(OCR1CL==255);
    meter=0; setup_pending=held=1;
    status.function_status=(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)|(1u<<FUNC_STATUS_MENU_ACTIVE);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_CONFIG_SPLASH); check(UI_VIEW_CONFIG);
    n=frames; held=0; check(UI_VIEW_CONFIG); assert(frames==n+1);
    setup_pending=0; status.function_status=0;
    display_handler_new_view(DISPLAY_HANDLER_VIEW_CONFIG_SPLASH); check(UI_VIEW_CONFIG);
    n=frames; check(UI_VIEW_CONFIG); assert(frames==n);
    restarting=held=1;
    display_handler_new_view(DISPLAY_HANDLER_VIEW_SHUTDOWN); check(UI_VIEW_SHUTDOWN);
    n=frames; held=0; check(UI_VIEW_SHUTDOWN); assert(frames==n+1);
    check(UI_VIEW_SHUTDOWN); assert(frames==n+1);
    status.function_status=(1u<<FUNC_STATUS_MENU_ACTIVE); check(UI_VIEW_SHUTDOWN);
    puts("Display integration: menu ownership, incremental meter pixel equivalence, separate rates, stale-text removal, remote rendering during LCD failure and full recovery passed");
    return 0;
}
