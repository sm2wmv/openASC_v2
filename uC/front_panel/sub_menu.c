/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * One tagged configuration per antenna; EEPROM structure layouts are unchanged.
 */
#include <string.h>
#include "sub_menu.h"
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
static unsigned char selected[4], destinations[4][SUB_MENU_ARRAY_STR_SIZE], destination_count[4];

struct_sub_menu_array *sub_menu_get_array_ptr(unsigned char i) { return i < 4 ? &config[i].array : 0; }
struct_sub_menu_stack *sub_menu_get_stack_ptr(unsigned char i) { return i < 4 ? &config[i].stack : 0; }
unsigned char sub_menu_get_type(unsigned char i)
{
    unsigned char type = i < 4 ? antenna_ctrl_get_sub_menu_type(i) : SUBMENU_NONE;
    return type == SUBMENU_VERT_ARRAY || type == SUBMENU_STACK ? type : SUBMENU_NONE;
}
unsigned char sub_menu_get_combination_count(unsigned char i)
{
    unsigned char count, type = sub_menu_get_type(i);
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
    if (pos >= sub_menu_get_combination_count(i)) return;
    selected[i] = pos;
    if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY && ethernet_is_active()) {
        unsigned char data[4] = { i, 0, pos, 0 };
        ethernet_send_data(0, REMOTE_COMMAND_ROTATOR_SET_HEADING, 4, data);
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
    if (count && main_get_inhibit_state() != INHIBIT_NOT_OK_TO_SEND_RADIO_TX)
        sub_menu_set_current_pos(i, (selected[i] + 1u) % count);
}
void sub_menu_pos_down(unsigned char i)
{
    unsigned char count = sub_menu_get_combination_count(i);
    if (count && main_get_inhibit_state() != INHIBIT_NOT_OK_TO_SEND_RADIO_TX)
        sub_menu_set_current_pos(i, selected[i] ? selected[i] - 1u : count - 1u);
}
static void deactivate(unsigned char i)
{
    if (destination_count[i]) {
        antenna_ctrl_deactivate_outputs(destinations[i], destination_count[i], BUS_CMD_DRIVER_DEACTIVATE_ALL_SUBMENU_ANT1_OUTPUTS + 3u * i);
        destination_count[i] = 0;
    }
}
void sub_menu_send_data_to_bus(unsigned char i, unsigned char pos)
{
    unsigned char length, *route, p, begin = 0, command;
    if (pos >= sub_menu_get_combination_count(i) || main_get_inhibit_state() == INHIBIT_NOT_OK_TO_SEND_RADIO_TX) return;
    command = BUS_CMD_DRIVER_ACTIVATE_SUBMENU_ANT1_OUTPUT + 3u * i;
    if (sub_menu_get_type(i) == SUBMENU_VERT_ARRAY) {
        length = config[i].array.output_str_dir_length[pos]; route = config[i].array.output_str_dir[pos];
    } else {
        length = config[i].stack.output_str_comb_length[pos]; route = config[i].stack.output_str_comb[pos];
    }
    if (length > SUB_MENU_ARRAY_STR_SIZE) return;
    /* Each group is OUTPUTS, FF, ADDRESS. Validate all groups before changing relays. */
    for (p = 0; p < length; ++p) {
        if (!route[p]) return;
        if (route[p] == OUTPUT_ADDR_DELIMITER) {
            if (p == begin || p + 1u >= length) return;
            ++p; begin = p + 1u;
        }
    }
    if (begin != length) return;
    deactivate(i);
    begin = 0;
    for (p = 0; p < length; ++p) {
        if (route[p] == OUTPUT_ADDR_DELIMITER) {
            unsigned char address = route[p + 1u];
            destinations[i][destination_count[i]++] = address;
            if (address) bus_add_tx_message(bus_get_address(), address, (1u << BUS_MESSAGE_FLAGS_NEED_ACK), command, p - begin, route + begin);
            else internal_comm_add_tx_message(command, p - begin, (char *)route + begin);
            ++p; begin = p + 1u;
        }
    }
}
void sub_menu_deactivate_all(void)
{
    unsigned char i;
    if (main_get_inhibit_state() == INHIBIT_NOT_OK_TO_SEND_RADIO_TX) return;
    for (i = 0; i < 4; ++i) deactivate(i);
}
void sub_menu_activate_all(void)
{
    unsigned char i;
    for (i = 0; i < 4; ++i) sub_menu_send_data_to_bus(i, 0);
}
static void set_first(unsigned char type, unsigned char pos)
{
    unsigned char i;
    if (main_get_inhibit_state() == INHIBIT_NOT_OK_TO_SEND_RADIO_TX) return;
    for (i = 0; i < 4; ++i) if (sub_menu_get_type(i) == type) {
        if (pos >= sub_menu_get_combination_count(i)) return;
        status.sub_menu_antenna_index = i;
        sub_menu_set_current_pos(i, pos); sub_menu_send_data_to_bus(i, pos);
        display_handler_repaint(); return;
    }
}
void sub_menu_set_array_dir(unsigned char pos) { set_first(SUBMENU_VERT_ARRAY, pos); }
void sub_menu_set_stack_comb(unsigned char pos) { set_first(SUBMENU_STACK, pos); }
