#include "front_panel/menu.h"
#include "front_panel/main.h"
#include "front_panel/errors.h"
#include "front_panel/powermeter.h"
#include "front_panel/led_control.h"
#include "front_panel/display_handler.h"
#include "front_panel/net_engine.h"
#include "controller_protocol.h"
#include "wmv_bus/bus.h"
#include <assert.h>
#include <stdio.h>
uint32_t event_queue_time(void) { return 0; }
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
static unsigned count,redraws,resets,band_changes,ptt_updates;
static uint8_t transmitting;
static uint8_t ethernet_detected;
static struct_setting settings;
unsigned int ethernet_get_control_port(void) { return net_control_port(settings.ethernet_port); }
unsigned char ethernet_get_chip_enabled(void) { return ethernet_detected; }
struct_setting *main_get_settings_ptr(void) { return &settings; }
static uint16_t faults;
static uint8_t blocking_band,blocking_address,menu_led;
static unsigned restored_views;
static wmv_failure failure;
static char drawn[6][26];
void glcd_clear(void) { count=0; memset(drawn,0,sizeof drawn); }
void glcd_text(unsigned char x,unsigned char y,unsigned char f,char *s,unsigned char n)
{ assert(x<128 && y<57 && count<6 && n<26 && f); memcpy(drawn[count++],s,n); }
void glcd_line(unsigned char x,unsigned char r,unsigned char y) { assert(x<128 && r<128 && y<64); }
void glcd_invert_area(unsigned char x,unsigned char r,unsigned char y,unsigned char b) { assert(x<=r && r<128 && y<=b && b<64); }
void glcd_update(unsigned int top,unsigned int bottom) { (void)top;(void)bottom; }
void display_handler_repaint(void) { ++redraws; }
void display_handler_new_view(unsigned int view) { assert(view==DISPLAY_HANDLER_VIEW_MENU); }
void display_handler_prev_view(void) { ++restored_views; }
void led_set_menu(enum enum_led_state state) { menu_led=state; }
void display_handler_new_view_powermeter(void) { ++redraws; }
void display_handler_set_backlight(unsigned char value) { assert(value<=100); }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char error_handler_get_state(unsigned char type) { assert(type<16); return !!(faults&(1u<<type)); }
unsigned char error_handler_clear_latched(void) { faults&=1u<<ERROR_TYPE_BAND_IN_USE; return 0; }
unsigned char error_handler_get_blocking_band(void) { return blocking_band; }
unsigned char error_handler_get_band_address(void) { return blocking_address; }
unsigned char bus_get_address(void) { return 25; }
uint8_t bus_get_failure(wmv_failure *out) { *out=failure; return failure.reason!=0; }
unsigned char main_set_new_band(unsigned char band) { assert(!band); ++band_changes; return 1; }
void main_set_band_change_mode(unsigned char mode) { assert(mode<=1); runtime_settings.band_change_mode=mode; }
void main_update_ptt_status(void) { ++ptt_updates; }
void event_set_antenna_disabled(unsigned char mask)
{ assert(status.selected_band && !transmitting); runtime_settings.antenna_disabled[status.selected_band-1u]=mask; ++ptt_updates; }
unsigned char antenna_ctrl_get_antenna_text_length(unsigned char i) { return i==0 ? 6 : 0; }
char *antenna_ctrl_get_antenna_text(unsigned char i) { (void)i; return "3/3 el"; }
void main_update_status_field(void) {}
void set_knob_function(unsigned char function) { (void)function; }
void forceHardReset(void) { ++resets; }
static void show(void) { menu_show(menu_curr_pos()); }

static uint8_t power_enabled,power_watts;
uint8_t cat_power_enabled(void) { return power_enabled; }
void cat_power_set_enabled(uint8_t v) { power_enabled=v; }
unsigned char eeprom_get_band_power(unsigned char b) { return b ? power_watts : 0; }
void eeprom_set_band_power(unsigned char b,unsigned char v) { assert(b && b<=BAND_MAX); power_watts=v; }
static uint8_t radio_model=7;
unsigned char radio_interface_get_model(void) { return radio_model; }
static uint8_t preamp_mode,cat_enabled=1,preamp_supported=1;
static unsigned preamp_commits;
unsigned char radio_get_cat_enabled(void) { return cat_enabled; }
unsigned char radio_interface_rx_preamp_available(void) { return cat_enabled && preamp_supported; }
unsigned char radio_interface_get_rx_preamp(void) { return preamp_mode; }
void radio_interface_set_rx_preamp(unsigned char mode)
{ assert(mode<=3 && !transmitting && radio_interface_rx_preamp_available()); preamp_mode=mode; ++preamp_commits; }

static void band_warning_tests(void)
{
    unsigned before=restored_views;
    status.function_status=0; faults=1u<<ERROR_TYPE_BAND_IN_USE;
    blocking_band=BAND_17M; blocking_address=254; menu_open_errors(); show();
    assert(!strcmp(drawn[1],"Band in use (17m)") && !strcmp(drawn[2],"openASC address: 254"));
    assert(!strcmp(drawn[3],"Clears when free") && menu_led==LED_STATE_ON);
    faults=0; menu_band_conflict_cleared();
    assert(!(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) && menu_led==LED_STATE_OFF && restored_views==before+1);

    faults=0xffff; menu_open_errors();
    menu_action(MENU_SCROLL_UP); menu_action(MENU_SCROLL_UP); show();
    assert(!strcmp(drawn[1],"Band in use (17m)") && !strcmp(drawn[5],"P3/4 Band box: 254"));
    faults=1u<<ERROR_TYPE_HIGH_VSWR; menu_band_conflict_cleared();
    assert(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)); /* Keep other errors visible. */
    faults=0; menu_band_conflict_cleared(); assert(restored_views==before+1);

    /* A manually opened menu, or navigation away and back, takes ownership. */
    menu_reset(); menu_set_pos(MENU_POS_SHOW_ERRORS); faults=1u<<ERROR_TYPE_BAND_IN_USE;
    menu_open_errors(); faults=0; menu_band_conflict_cleared();
    assert(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE));
    status.function_status=0; menu_reset(); faults=1u<<ERROR_TYPE_BAND_IN_USE; menu_open_errors();
    menu_action(MENU_SCROLL_UP); menu_action(MENU_SCROLL_DOWN);
    faults=0; menu_band_conflict_cleared(); assert(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE));
    status.function_status=0; menu_reset(); faults=1u<<ERROR_TYPE_BAND_IN_USE; menu_open_errors();
    status.function_status=0; menu_reset(); menu_set_pos(MENU_POS_SHOW_ERRORS);
    status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE;
    faults=0; menu_band_conflict_cleared(); assert(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE));
    assert(restored_views==before+1);
    status.function_status=0; blocking_band=blocking_address=0; menu_reset();
}
static void native_settings(void)
{
    uint16_t value;
    menu_reset(); status.selected_band=BAND_40M; transmitting=0;
    assert(menu_write_value(CTRL_RADIO_PTT,1)==CTRL_OK);
    assert(menu_read_value(CTRL_RADIO_PTT,&value) && value==1);
    menu_set_pos(MENU_POS_RADIO_PTT); menu_action(MENU_BUTTON_PRESSED);
    assert(menu_write_value(CTRL_RADIO_PTT,0)==CTRL_BUSY); /* Do not overwrite the physical editor. */
    menu_reset(); transmitting=1;
    assert(menu_write_value(CTRL_RADIO_PTT,0)==CTRL_PTT && runtime_settings.radio_ptt_output);
    assert(menu_write_value(CTRL_ANT_DISABLED,1)==CTRL_PTT);
    assert(menu_write_value(CTRL_BACKLIGHT,42)==CTRL_OK && runtime_settings.lcd_backlight_value==42);
    assert(menu_write_value(CTRL_METER,23)==CTRL_OK && runtime_settings.powermeter_address==23);
    transmitting=0;
    assert(menu_write_value(CTRL_RADIO_PTT,2)==CTRL_INVALID);
    assert(menu_write_value(CTRL_BACKLIGHT,101)==CTRL_INVALID);
    assert(menu_write_value(CTRL_METER,255)==CTRL_INVALID);
    assert(menu_write_value(CTRL_ANT_DISABLED,16)==CTRL_INVALID);
    assert(menu_write_value(CTRL_BAND_POWER,111)==CTRL_INVALID);
    radio_model=6;
    assert(menu_write_value(CTRL_BAND_POWER,4)==CTRL_INVALID);
    assert(menu_write_value(CTRL_BAND_POWER,200)==CTRL_OK && power_watts==200);
    assert(menu_write_value(CTRL_BAND_POWER,201)==CTRL_INVALID);
    status.selected_band=0;
    assert(!menu_read_value(CTRL_BAND_POWER,&value));
    assert(menu_write_value(CTRL_BAND_POWER,50)==CTRL_UNSUPPORTED);
    cat_enabled=0; assert(menu_write_value(CTRL_RX_PREAMP,2)==CTRL_UNSUPPORTED);
    assert(menu_write_value(255,0)==CTRL_UNSUPPORTED);
}
int main(void)
{
    unsigned i;
    menu_init(); assert(!menu_curr_pos());
    memcpy(settings.ethernet_ip_addr,(uint8_t[]){192,168,1,130},4);
    memcpy(settings.ethernet_gateway,(uint8_t[]){192,168,1,1},4); settings.ethernet_port=64335;
    menu_set_pos(MENU_POS_ETHERNET); show();
    assert(count==2 && !strcmp(drawn[1],"No Ethernet module"));
    ethernet_detected=1; show();
    assert(count==5 && !strcmp(drawn[1],"IP: 192.168.1.130") && !strcmp(drawn[2],"GW: 192.168.1.1"));
    assert(!strcmp(drawn[3],"Main: 64335") && !strcmp(drawn[4],"Control: 64336"));
    menu_action(MENU_BUTTON_PRESSED); show();
    assert(!runtime_settings.ethernet_local_mode && !strcmp(drawn[1],"IP: 192.168.1.130"));
    memset(settings.ethernet_ip_addr,255,4); memset(settings.ethernet_gateway,255,4); settings.ethernet_port=65535; show();
    assert(!strcmp(drawn[1],"IP: 255.255.255.255") && !strcmp(drawn[2],"GW: 255.255.255.255"));
    assert(!strcmp(drawn[3],"Main: 65535") && !strcmp(drawn[4],"Control: 65534"));
    ethernet_detected=0; show(); assert(count==2 && !drawn[2][0]);
    menu_action(MENU_BUTTON_PRESSED); show(); assert(!runtime_settings.ethernet_local_mode);
    menu_action(MENU_SCROLL_UP); assert(menu_curr_pos()==MENU_POS_RADIO_POWER);
    runtime_settings.radio_ptt_output=1;
    menu_set_pos(MENU_POS_RADIO_PTT); menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP);
    transmitting=1; menu_action(MENU_BUTTON_PRESSED); show();
    assert(runtime_settings.radio_ptt_output==1 && !strcmp(drawn[3],"Release PTT to apply"));
    transmitting=0; show(); assert(!drawn[3][0] && runtime_settings.radio_ptt_output);
    menu_action(MENU_BUTTON_PRESSED); assert(!runtime_settings.radio_ptt_output);
    menu_set_pos(MENU_POS_ANT_STATUS); status.selected_band=0; show(); assert(!strcmp(drawn[1],"No band selected"));
    menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP); assert(menu_curr_pos()==MENU_POS_AMP_STATUS);
    status.selected_band=255; menu_set_pos(MENU_POS_ANT_STATUS); show(); assert(!strcmp(drawn[1],"No band selected"));
    status.selected_band=9; menu_action(MENU_BUTTON_PRESSED);
    show(); assert(!strcmp(drawn[1],"[x] 3/3 el") && !strcmp(drawn[5],"Done"));
    for(i=0;i<4;++i) { menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP); }
    assert(runtime_settings.antenna_disabled[8]==15 && ptt_updates);
    menu_action(MENU_SCROLL_DOWN); transmitting=1; menu_action(MENU_BUTTON_PRESSED);
    assert(runtime_settings.antenna_disabled[8]==15); transmitting=0;
    show(); assert(count==6 && !strcmp(drawn[4],"[ ] A4"));
    menu_action(MENU_BUTTON_PRESSED); assert(runtime_settings.antenna_disabled[8]==7);
    menu_action(MENU_SCROLL_UP); menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP);
    assert(menu_curr_pos()==MENU_POS_AMP_STATUS); /* Done returns to page navigation. */
    menu_set_pos(MENU_POS_BACKLIGHT_LEVEL); menu_action(MENU_BUTTON_PRESSED);
    for(i=0;i<120;++i) menu_action(MENU_SCROLL_UP);
    assert(runtime_settings.lcd_backlight_value==100);
    for(i=0;i<120;++i) menu_action(MENU_SCROLL_DOWN);
    assert(!runtime_settings.lcd_backlight_value);
    powermeter_init(100,50); powermeter_update_values(1000,200,300,1);
    menu_set_pos(MENU_POS_SHOW_POWERMETER_ADDR); menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP);
    assert(runtime_settings.powermeter_address==1 && !powermeter_get_fwd_power() && !powermeter_get_vswr());
    assert(powermeter_get_text_update_rate()==100 && powermeter_get_bargraph_update_rate()==50);
    powermeter_update_values(1500,100,150,2); menu_action(MENU_SCROLL_DOWN);
    assert(!runtime_settings.powermeter_address && !powermeter_get_ref_power());
    /* A click at the address bound keeps the current source and its reading. */
    powermeter_update_values(150,10,110,0); menu_action(MENU_SCROLL_DOWN);
    assert(powermeter_get_fwd_power()==150);
    for(i=0;i<300;++i) menu_action(MENU_SCROLL_UP);
    assert(runtime_settings.powermeter_address==254); /* 255 is not a valid WMV peer address. */
    powermeter_update_values(150,10,110,0); menu_action(MENU_SCROLL_UP);
    assert(runtime_settings.powermeter_address==254 && powermeter_get_fwd_power()==150);
    faults=0xffff; menu_set_pos(MENU_POS_SHOW_ERRORS); show();
    assert(!strcmp(drawn[1],"Bus resend") && !strcmp(drawn[5],"P1/4  Push: clear"));
    failure=(wmv_failure){WMV_FAILURE_ACK,254,0x16,8}; show();
    assert(!strcmp(drawn[1],"Resend A254 C16 x8"));
    failure.reason=WMV_FAILURE_TX; show(); assert(!strcmp(drawn[1],"TX stall A254 C16"));
    failure.reason=WMV_FAILURE_FULL; show(); assert(!strcmp(drawn[1],"TX full A254 C16"));
    failure.reason=WMV_FAILURE_UNSYNCHRONIZED; show(); assert(!strcmp(drawn[1],"No sync A254 C16"));
    failure.reason=WMV_FAILURE_INVALID; show(); assert(!strcmp(drawn[1],"Bad msg A254 C16"));
    menu_action(MENU_SCROLL_UP); show(); assert(!strcmp(drawn[1],"Int. comm resend"));
    menu_action(MENU_SCROLL_UP); show(); assert(!strcmp(drawn[1],"Band in use"));
    menu_action(MENU_SCROLL_UP); show(); assert(!strcmp(drawn[4],"Settings storage"));
    menu_action(MENU_SCROLL_DOWN); show(); assert(!strcmp(drawn[1],"Band in use"));
    menu_action(MENU_BUTTON_PRESSED); show();
    assert(faults==(1u<<ERROR_TYPE_BAND_IN_USE) && band_changes==1 && !strcmp(drawn[1],"Band in use"));
    assert(!strcmp(drawn[2],"Clears when free"));
    menu_action(MENU_BUTTON_PRESSED); assert(faults==(1u<<ERROR_TYPE_BAND_IN_USE));
    faults=0; show(); assert(!strcmp(drawn[1],"No errors"));
    menu_set_pos(MENU_POS_AMP_STATUS); status.amp_band=255; status.amp_op_status=255; show();
    assert(strstr(drawn[4],"None") && strstr(drawn[3],"Standby"));
    menu_set_pos(MENU_POS_MISC); menu_action(MENU_BUTTON_PRESSED); transmitting=1;
    menu_action(MENU_BUTTON_PRESSED); assert(!resets); transmitting=0; menu_action(MENU_BUTTON_PRESSED); assert(resets==1);
    status.selected_band=1; menu_set_pos(MENU_POS_RADIO_POWER); menu_action(MENU_BUTTON_PRESSED);
    menu_action(MENU_SCROLL_DOWN); transmitting=1; menu_action(MENU_BUTTON_PRESSED); assert(!power_enabled);
    transmitting=0; menu_action(MENU_BUTTON_PRESSED); assert(power_enabled);
    menu_set_pos(MENU_POS_BAND_POWER); menu_action(MENU_BUTTON_PRESSED);
    for(i=0;i<120;++i) menu_action(MENU_SCROLL_UP);
    menu_action(MENU_BUTTON_PRESSED); assert(power_watts==110);
    menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_DOWN);
    status.selected_band=2; menu_action(MENU_BUTTON_PRESSED); assert(power_watts==110);
    status.selected_band=0; preamp_mode=2; menu_set_pos(MENU_POS_RX_PREAMP); show();
    assert(count==6 && !strcmp(drawn[0],"RX preamp") && !strcmp(drawn[1],"Disabled"));
    assert(!strcmp(drawn[2],"IPO / Preamp off") && !strcmp(drawn[3],"AMP 1") && !strcmp(drawn[4],"AMP 2"));
    menu_action(MENU_BUTTON_PRESSED);
    for(i=0;i<10;++i) menu_action(MENU_SCROLL_UP);
    transmitting=1; show(); assert(!strcmp(drawn[5],"Release PTT to apply"));
    menu_action(MENU_BUTTON_PRESSED); assert(!preamp_commits && preamp_mode==2);
    transmitting=0; menu_action(MENU_BUTTON_PRESSED); assert(preamp_commits==1 && preamp_mode==3);
    menu_action(MENU_BUTTON_PRESSED);
    for(i=0;i<10;++i) menu_action(MENU_SCROLL_DOWN);
    menu_action(MENU_BUTTON_PRESSED); assert(preamp_commits==2 && !preamp_mode);
    cat_enabled=0; show(); assert(count==2 && !strcmp(drawn[1],"CAT disabled"));
    menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP); assert(menu_curr_pos()!=MENU_POS_RX_PREAMP);
    cat_enabled=1; preamp_supported=0; menu_set_pos(MENU_POS_RX_PREAMP); show();
    assert(count==2 && !strcmp(drawn[1],"Unsupported radio"));
    menu_action(MENU_BUTTON_PRESSED); menu_action(MENU_SCROLL_UP); assert(menu_curr_pos()!=MENU_POS_RX_PREAMP);
    assert(preamp_commits==2); preamp_supported=1;
    menu_reset();
    for(i=0;i<1000;++i) { menu_action((uint8_t)(i%3)); show(); assert(menu_curr_pos()<14); }
    assert(redraws>1000);
    band_warning_tests();
    native_settings();
    puts("Menus: bounded rows, all error pages, no-band/invalid-band handling, editor limits, unknown amplifier data and PTT-safe commits passed");
    return 0;
}
