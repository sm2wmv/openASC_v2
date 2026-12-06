/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "panel_status.h"
#include "../panel_protocol.h"
#include "main.h"
#include "antenna_ctrl.h"
#include "radio_interface.h"
#include "sub_menu.h"
#include "led_control.h"
#include "computer_interface.h"
#include "../wmv_bus/bus.h"
static void word(uint8_t *p,uint16_t v) { p[0]=v>>8; p[1]=(uint8_t)v; }
void panel_status_snapshot(uint8_t *d,const uint8_t *session)
{
    uint8_t i;
    memset(d,0,PANEL_STATUS_SIZE); d[0]=PANEL_VERSION; memcpy(d+1,session,4);
    d[5]=status.selected_band; d[6]=bus_get_address(); d[7]=status.selected_ant;
    d[8]=radio_get_ptt_status(); d[9]=runtime_settings.band_change_mode;
    d[10]=((status.function_status&(1u<<FUNC_STATUS_RXANT)) ? 1u : 0u) |
        (status.txrx_mode ? 2u : 0u) | (main_get_txrx_enabled() ? 4u : 0u) |
        (main_get_inhibit_state()==INHIBIT_NOT_OK_TO_SEND ? 8u : 0u) |
        ((computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) ? 16u : 0u) |
        ((led_get_status()&(1u<<LED_STATUS_ERROR)) ? 32u : 0u);
    d[11]=status.selected_rx_antenna; word(d+12,antenna_ctrl_get_context()); d[14]=status.current_band_portion;
    d[15]=runtime_settings.powermeter_address ? runtime_settings.powermeter_address :
        (status.selected_band ? main_get_powermeter_address(status.selected_band-1u) : 0);
    for(i=0;i<4;++i) {
        uint8_t *p=d+16u+7u*i;
        p[6]=255;
        if(!status.selected_band) continue;
        if(sub_menu_get_type(i)==SUBMENU_VERT_ARRAY) {
            p[0]=2; word(p+3,sub_menu_get_current_pos(i)); p[6]=0;
        } else if(antenna_ctrl_get_rotator_addr(i)) {
            p[0]=1; p[1]=antenna_ctrl_get_rotator_addr(i); p[2]=antenna_ctrl_get_rotator_sub_addr(i);
            word(p+3,antenna_ctrl_get_direction(i)); p[5]=antenna_ctrl_get_rotator_flags(i);
            p[6]=antenna_ctrl_get_direction_age(i);
        }
    }
}
