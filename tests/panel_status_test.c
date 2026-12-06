#include "front_panel/panel_status.h"
#include "panel_protocol.h"
#include "front_panel/main.h"
#include "front_panel/led_control.h"
#include "front_panel/sub_menu.h"
#include <assert.h>
#include <stdio.h>
struct_status status;
struct_runtime_settings runtime_settings;
unsigned char bus_get_address(void) { return 254; }
unsigned char radio_get_ptt_status(void) { return 5; }
unsigned char main_get_txrx_enabled(void) { return 1; }
enum enum_inhibit_state main_get_inhibit_state(void) { return INHIBIT_NOT_OK_TO_SEND; }
unsigned char main_get_powermeter_address(unsigned char band) { assert(band==BAND_60M-1); return 42; }
unsigned char led_get_ptt_status(void) { return LED_PTT_STATUS_INHIBIT; }
unsigned int led_get_status(void) { return 1u<<LED_STATUS_ERROR; }
unsigned char computer_interface_is_active(void) { return 0; }
unsigned int antenna_ctrl_get_context(void) { return 0x1234; }
unsigned char sub_menu_get_type(unsigned char i) { return i==2 ? SUBMENU_VERT_ARRAY : 0; }
unsigned char sub_menu_get_current_pos(unsigned char i) { assert(i==2); return 1; }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char i) { return i<2 ? 8 : 0; }
unsigned char antenna_ctrl_get_rotator_sub_addr(unsigned char i) { return i; }
unsigned int antenna_ctrl_get_direction(unsigned char i) { return 278+i; }
unsigned char antenna_ctrl_get_rotator_flags(unsigned char i) { return i ? 2 : 8; }
unsigned char antenna_ctrl_get_direction_age(unsigned char i) { return i ? 255 : 3; }
int main(void) {
    uint8_t d[PANEL_STATUS_SIZE+2]={0},session[4]={1,2,3,4};
    d[44]=0xa5; d[45]=0x5a;
    status.selected_band=BAND_60M; status.selected_ant=0x43; status.txrx_mode=1;
    status.function_status=1u<<FUNC_STATUS_RXANT; status.selected_rx_antenna=12;
    status.current_band_portion=5; runtime_settings.band_change_mode=1;
    panel_status_snapshot(d,session);
    assert(d[0]==1 && d[1]==1 && d[4]==4 && d[5]==BAND_60M && d[6]==254 && d[7]==0x43);
    assert(d[8]==5 && d[9]==1 && d[10]==47 && d[11]==12 && d[12]==0x12 && d[13]==0x34 && d[14]==5);
    assert(d[15]==42);
    assert(d[16]==1 && d[17]==8 && d[18]==0 && d[19]==1 && d[20]==22 && d[21]==8 && d[22]==3);
    assert(d[23]==1 && d[25]==1 && d[29]==255);
    assert(d[30]==2 && d[34]==1 && d[36]==0 && d[37]==0 && d[43]==255);
    assert(d[44]==0xa5 && d[45]==0x5a);
    status.selected_band=0; panel_status_snapshot(d,session);
    assert(!d[16] && !d[23] && !d[30] && !d[37]);
    puts("Panel telemetry: bounded raw selections/PTT, session/context, rotator identity/age and array state passed");
    return 0;
}
