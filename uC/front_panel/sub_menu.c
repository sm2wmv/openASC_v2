/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * One tagged configuration per antenna; EEPROM structure layouts are unchanged.
 */
#include <string.h>
#include "sub_menu.h"
#include "output_routes.h"
#include "radio_interface.h"
#include "antenna_ctrl.h"
#include "eeprom.h"
#include "ethernet.h"
#include "display_handler.h"
#include "../internal_comm.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
#include "../remote_commands.h"

typedef union { struct_sub_menu_array array; struct_sub_menu_stack stack; } submenu_config;
static submenu_config config[4];
static unsigned char selected[4];

struct_sub_menu_array *sub_menu_get_array_ptr(unsigned char i) { return i < 4 ? &config[i].array : 0; }
struct_sub_menu_stack *sub_menu_get_stack_ptr(unsigned char i) { return i < 4 ? &config[i].stack : 0; }
unsigned char sub_menu_get_type(unsigned char i)
{
    unsigned char type = i < 4 ? antenna_ctrl_get_sub_menu_type(i) : SUBMENU_NONE;
    return type == SUBMENU_VERT_ARRAY || type == SUBMENU_STACK ? type : SUBMENU_NONE;
}
unsigned char sub_menu_get_combination_count(unsigned char i)
{
    unsigned char count, type;
    /* Submenus require an active band, even if configuration is still loaded.
     * This also rejects keypad/map commands and deferred changes at None. */
    if(!status.selected_band || status.selected_band>BAND_MAX) return 0;
    type = sub_menu_get_type(i);
    if (type == SUBMENU_VERT_ARRAY) { count = config[i].array.direction_count; return count <= 8 ? count : 0; }
    if (type == SUBMENU_STACK) { count = config[i].stack.comb_count; return count <= 6 ? count : 0; }
    return 0;
}
void sub_menu_load(unsigned char band)
{
    unsigned char i;
    for (i = 0; i < 4; ++i) {
        memset(&config[i], 0, sizeof config[i]); selected[i] = 0;
        if (band >= 1 && band <= BAND_MAX) {
            if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY) eeprom_get_ant_sub_menu_array_structure(band, i, &config[i].array);
            else if (sub_menu_get_type(i) == SUBMENU_STACK) eeprom_get_ant_sub_menu_stack_structure(band, i, &config[i].stack);
        }
    }
}
unsigned char *sub_menu_get_text(unsigned char i, unsigned char pos)
{
    if (pos >= sub_menu_get_combination_count(i)) return (unsigned char *)"";
    if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY) return config[i].array.direction_name[pos];
    return config[i].stack.comb_name[pos];
}
unsigned char sub_menu_get_current_pos(unsigned char i) { return i < 4 ? selected[i] : 0; }
void sub_menu_set_current_pos(unsigned char i, unsigned char pos)
{
    if (pos >= sub_menu_get_combination_count(i) || radio_get_ptt_status()) return;
    selected[i] = pos;
    if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY && ethernet_is_active()) {
        unsigned char data[4] = { i, 0, pos, 0 };
        ethernet_send_data(ETHERNET_BROADCAST_SOCKET, REMOTE_COMMAND_ROTATOR_SET_HEADING, 4, data);
    }
}
unsigned char sub_menu_get_count(void)
{
    unsigned char i, count = 0;
    for (i = 0; i < 4; ++i) if (sub_menu_get_combination_count(i)) ++count;
    return count;
}
void sub_menu_pos_up(unsigned char i)
{
    unsigned char count = sub_menu_get_combination_count(i);
    if (count && !radio_get_ptt_status()) {
        unsigned char next=selected[i]+1u;
        if(next>=count) next=0;
        if(next!=selected[i]) sub_menu_set_current_pos(i,next);
    }
}
void sub_menu_pos_down(unsigned char i)
{
    unsigned char count = sub_menu_get_combination_count(i);
    if (count && !radio_get_ptt_status()) {
        unsigned char next=selected[i] && selected[i]<count ? selected[i]-1u : count-1u;
        if(next!=selected[i]) sub_menu_set_current_pos(i,next);
    }
}
void sub_menu_send_data_to_bus(unsigned char i,unsigned char pos)
{
    if(pos>=sub_menu_get_combination_count(i) || radio_get_ptt_status()) return;
    if(sub_menu_get_type(i)==SUBMENU_VERT_ARRAY)
        output_route_set(ROUTE_SUBMENU1+i,config[i].array.output_str_dir[pos],config[i].array.output_str_dir_length[pos]);
    else output_route_set(ROUTE_SUBMENU1+i,config[i].stack.output_str_comb[pos],config[i].stack.output_str_comb_length[pos]);
}
void sub_menu_deactivate_all(void)
{
    unsigned char i;
    for(i=0;i<4;++i) output_route_clear(ROUTE_SUBMENU1+i);
}
void sub_menu_activate_all(void)
{
    unsigned char i;
    /* Knob focus can move to another antenna before its deferred commit.
     * Apply each selected position; the route worker coalesces unchanged data. */
    for (i = 0; i < 4; ++i) sub_menu_send_data_to_bus(i, selected[i]);
}
static void set_first(unsigned char type, unsigned char pos)
{
    unsigned char i;
    if (radio_get_ptt_status()) return;
    for (i = 0; i < 4; ++i) if (sub_menu_get_type(i) == type) {
        unsigned char count=sub_menu_get_combination_count(i);
        if(!count) continue;
        if(pos>=count) return;
        status.sub_menu_antenna_index = i;
        sub_menu_set_current_pos(i, pos); sub_menu_send_data_to_bus(i, pos);
        display_handler_repaint(); return;
    }
}
void sub_menu_set_array_dir(unsigned char pos) { set_first(SUBMENU_VERT_ARRAY, pos); }
void sub_menu_set_stack_comb(unsigned char pos) { set_first(SUBMENU_STACK, pos); }
