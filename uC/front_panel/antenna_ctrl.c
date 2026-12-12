/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Bounded configuration access and explicit ownership of each output group.
 */
#include <string.h>
#include <avr/pgmspace.h>
#include "antenna_ctrl.h"
#include "rotator_commands.h"
#include "output_routes.h"
#include "route_codec.h"
#include "radio_interface.h"
#include "eeprom.h"
#include "event_handler.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
#include "../event_queue.h"
static struct_antenna current_antennas;
static uint32_t direction_time[4];
static uint8_t direction_seen;
static uint16_t band_context;
static struct_rx_antennas rx_antennas;
static uint8_t last_rotated_antenna=255;
struct_antenna *antenna_ctrl_get_antenna_ptr(void) { return &current_antennas; }
struct_rx_antennas *antenna_ctrl_get_rx_antenna_ptr(void) { return &rx_antennas; }
unsigned char antenna_ctrl_check_address_in_use(unsigned char address)
{
    uint8_t group;
    for(group=0;group<ROUTE_COUNT;++group)
        if(group!=ROUTE_BAND && output_route_uses(group,address)) return 1;
    return 0;
}
unsigned char antenna_ctrl_get_comb_value(unsigned char mask)
{
    static const uint8_t map[16] PROGMEM={15,0,1,4,2,5,7,10,3,6,8,11,9,12,13,14};
    return mask<16 ? pgm_read_byte(map+mask) : 255;
}
unsigned char antenna_ctrl_comb_allowed(unsigned char mask)
{ return !!(current_antennas.antenna_comb_allowed&(1u<<antenna_ctrl_get_comb_value(mask&15u))); }
unsigned char antenna_ctrl_antenna_selected(void) { return status.selected_ant&15u; }
unsigned char antenna_ctrl_rx_antenna_selected(void) { return status.selected_rx_antenna; }
static void antenna_route(uint8_t group,uint8_t mask)
{
    uint8_t index=antenna_ctrl_get_comb_value(mask);
    if(index>=15) output_route_clear(group);
    else output_route_set(group,current_antennas.antenna_comb_output_str[index],current_antennas.antenna_output_length[index]);
}
void antenna_ctrl_send_ant_data_to_bus(void) { antenna_route(ROUTE_ANT,status.selected_ant&15u); }
void antenna_ctrl_send_tx_ant_comb_to_bus(void) { antenna_route(ROUTE_TX_COMB,status.selected_ant&15u); }
void antenna_ctrl_send_rx_ant_comb_to_bus(void) { antenna_route(ROUTE_RX_COMB,status.selected_ant>>4); }
void antenna_ctrl_enable_txrx_mode(void)
{
    output_route_clear(ROUTE_ANT);
    antenna_ctrl_send_tx_ant_comb_to_bus(); antenna_ctrl_send_rx_ant_comb_to_bus();
}
void antenna_ctrl_disable_txrx_mode(void)
{
    output_route_clear(ROUTE_TX_COMB); output_route_clear(ROUTE_RX_COMB);
    antenna_ctrl_send_ant_data_to_bus();
}
void antenna_ctrl_send_rx_ant_data_to_bus(unsigned char index)
{
    if(index<RX_ANT_MAX_COUNT)
        output_route_set(ROUTE_RX_ANT,(const uint8_t*)rx_antennas.output_str[index],rx_antennas.output_length[index]);
}
void antenna_ctrl_change_rx_ant(unsigned char index)
{
    if(!index) output_route_clear(ROUTE_RX_ANT);
    else if(antenna_ctrl_rx_exists(index)) antenna_ctrl_send_rx_ant_data_to_bus(index-1u);
}
void antenna_ctrl_send_rx_ant_band_data_to_bus(char band)
{
    uint8_t slot=band==BAND_60M ? 4 : (uint8_t)band-1u;
    if((band>=BAND_160M && band<=BAND_30M) || band==BAND_60M)
        output_route_set(ROUTE_RX_BAND,(const uint8_t*)rx_antennas.band_output_str[slot],rx_antennas.band_output_length[slot]);
    else output_route_clear(ROUTE_RX_BAND);
}
void antenna_ctrl_deactivate_all(void) { output_route_clear(ROUTE_ANT); }
void antenna_ctrl_deactivate_all_rx_band(void) { output_route_clear(ROUTE_RX_BAND); }
void antenna_ctrl_set_antenna_text(char *text,unsigned char index)
{
    uint8_t n=0;
    if(index>=4 || !text) return;
    while(n<ANTENNA_TEXT_SIZE && text[n]) ++n;
    memset(current_antennas.antenna_text[index],0,ANTENNA_TEXT_SIZE);
    memcpy(current_antennas.antenna_text[index],text,n); current_antennas.antenna_text_length[index]=n;
}
char *antenna_ctrl_get_antenna_text(unsigned char index) { return index<4 ? current_antennas.antenna_text[index] : ""; }
unsigned char antenna_ctrl_get_antenna_text_length(unsigned char index)
{ uint8_t n=index<4 ? current_antennas.antenna_text_length[index] : 0; return n<=ANTENNA_TEXT_SIZE ? n : 0; }
void antenna_ctrl_set_output_comb(unsigned char *data,unsigned char index,unsigned char length)
{
    if(index>=15 || !route_valid(data,length,ANTENNA_OUTPUT_COMB_SIZE)) return;
    memset(current_antennas.antenna_comb_output_str[index],0,ANTENNA_OUTPUT_COMB_SIZE);
    if(length) memcpy(current_antennas.antenna_comb_output_str[index],data,length);
    current_antennas.antenna_output_length[index]=length;
}
unsigned char *antenna_ctrl_get_output_comb(unsigned char index)
{ return index<15 ? current_antennas.antenna_comb_output_str[index] : (uint8_t*)""; }
unsigned char antenna_ctrl_get_output_comb_length(unsigned char index)
{ uint8_t n=index<15 ? current_antennas.antenna_output_length[index] : 0; return n<=ANTENNA_OUTPUT_COMB_SIZE ? n : 0; }
void antenna_ctrl_set_antenna_data(struct_antenna *data) { if(data) memcpy(&current_antennas,data,sizeof current_antennas); }
void antenna_ctrl_set_rx_antenna_data(struct_rx_antennas *data) { if(data) memcpy(&rx_antennas,data,sizeof rx_antennas); }
unsigned char antenna_ctrl_rx_exists(unsigned char selection)
{
    return selection && selection<=RX_ANT_MAX_COUNT && rx_antennas.name[selection-1u][0] &&
        rx_antennas.name_length[selection-1u] && rx_antennas.name_length[selection-1u]<=RX_ANTENNA_NAME_LENGTH;
}
unsigned char antenna_ctrl_get_rx_antenna_count(void)
{
    uint8_t i,n=0;
    for(i=1;i<=RX_ANT_MAX_COUNT;++i) if(antenna_ctrl_rx_exists(i)) ++n;
    return n;
}
unsigned char antenna_ctrl_next_rx(unsigned char selection,unsigned char up)
{
    uint8_t i;
    if(selection>RX_ANT_MAX_COUNT) selection=0;
    for(i=0;i<RX_ANT_MAX_COUNT;++i) {
        if(up) selection=selection<RX_ANT_MAX_COUNT ? selection+1u : 1;
        else selection=selection>1 ? selection-1u : RX_ANT_MAX_COUNT;
        if(antenna_ctrl_rx_exists(selection)) return selection;
    }
    return 0;
}
char *antenna_ctrl_get_rx_antenna_name(unsigned char index) { return index<RX_ANT_MAX_COUNT ? rx_antennas.name[index] : ""; }
unsigned char antenna_ctrl_get_rx_antenna_name_length(unsigned char index)
{ uint8_t n=index<RX_ANT_MAX_COUNT ? rx_antennas.name_length[index] : 0; return n<=RX_ANTENNA_NAME_LENGTH ? n : 0; }
char *antenna_ctrl_get_rx_antenna_output_str(unsigned char index) { return index<RX_ANT_MAX_COUNT ? rx_antennas.output_str[index] : ""; }
void antenna_ctrl_select_default_ant(void)
{
    switch(current_antennas.default_antenna) {
    case 0: event_tx_button1_pressed(); break;
    case 1: event_tx_button2_pressed(); break;
    case 2: event_tx_button3_pressed(); break;
    case 3: event_tx_button4_pressed(); break;
    default: break;
    }
}
void antenna_ctrl_ant_read_eeprom(unsigned char band)
{
    uint8_t i;
    event_reset_antenna_buttons();
    direction_seen=0; ++band_context;
    if(band && band<=BAND_MAX) eeprom_get_antenna_data(&current_antennas,band);
    else memset(&current_antennas,0,sizeof current_antennas);
    event_reset_rotators();
    last_rotated_antenna=255;
    for(i=0;i<4;++i) if(antenna_ctrl_get_rotator_addr(i)) { last_rotated_antenna=i; break; }
    main_update_status_field();
}
void antenna_ctrl_rx_ant_read_eeprom(void) { eeprom_get_rx_antenna_data(&rx_antennas); }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char index)
{ return index<4 && (current_antennas.antenna_flag[index]&(1u<<ANTENNA_ROTATOR_FLAG)) ? current_antennas.rotator_addr[index] : 0; }
unsigned char antenna_ctrl_get_rotator_sub_addr(unsigned char index)
{ return antenna_ctrl_get_rotator_addr(index) ? current_antennas.rotator_sub_addr[index] : 0; }
unsigned char antenna_ctrl_get_rotatable(void)
{
    uint8_t i,mask=0;
    for(i=0;i<4;++i) if(antenna_ctrl_get_rotator_addr(i)) mask|=1u<<i;
    return mask;
}
void antenna_ctrl_set_antenna_to_rotate(unsigned char index)
{ last_rotated_antenna=antenna_ctrl_get_rotator_addr(index) ? index : 255; main_update_status_field(); }
unsigned char antenna_ctrl_get_antenna_to_rotate(void) { return last_rotated_antenna; }
unsigned char antenna_ctrl_rotate(unsigned char index,unsigned int heading)
{
    uint8_t address=antenna_ctrl_get_rotator_addr(index);
    if(!status.selected_band || status.selected_band>BAND_MAX || !address) return 0;
    if(heading<current_antennas.rotator_min_heading[index] ||
       (uint32_t)heading>(uint32_t)current_antennas.rotator_min_heading[index]+current_antennas.rotator_max_rotation[index]) return 0;
    if(!rotator_command(address,current_antennas.rotator_sub_addr[index],BUS_CMD_ROTATOR_SET_ANGLE,heading)) return 0;
    last_rotated_antenna=index;
    return 1;
}
static uint8_t rotate(uint8_t index,uint8_t command)
{
    uint8_t address=antenna_ctrl_get_rotator_addr(index);
    if(command!=BUS_CMD_ROTATOR_STOP && (!status.selected_band || status.selected_band>BAND_MAX)) return 0;
    return address && rotator_command(address,current_antennas.rotator_sub_addr[index],command,0);
}
unsigned char antenna_ctrl_start_manual_rotation(unsigned char index,unsigned char clockwise)
{
    uint8_t command=clockwise ? BUS_CMD_ROTATOR_ROTATE_CW : BUS_CMD_ROTATOR_ROTATE_CCW;
    if(!rotate(index,command)) return 0;
    antenna_ctrl_set_antenna_to_rotate(index);
    return 1;
}
void antenna_ctrl_rotate_cw(void) { rotate(last_rotated_antenna,BUS_CMD_ROTATOR_ROTATE_CW); }
void antenna_ctrl_rotate_ccw(void) { rotate(last_rotated_antenna,BUS_CMD_ROTATOR_ROTATE_CCW); }
void antenna_ctrl_rotate_stop(void) { rotate(last_rotated_antenna,BUS_CMD_ROTATOR_STOP); }
unsigned char antenna_ctrl_rotate_stop_target(unsigned char address,unsigned char sub_address)
{ return rotator_command(address,sub_address,BUS_CMD_ROTATOR_STOP,0); }
void antenna_ctrl_set_comb_allowed(unsigned int value) { current_antennas.antenna_comb_allowed=value; }
unsigned int antenna_ctrl_get_comb_allowed(void) { return current_antennas.antenna_comb_allowed; }
void antenna_ctrl_set_direction(unsigned int value,unsigned char index) {
    if(index<4) {
        current_antennas.antenna_direction[index]=value;
        direction_time[index]=event_queue_time(); direction_seen|=1u<<index;
    }
}
unsigned int antenna_ctrl_get_context(void) { return band_context; }
unsigned char antenna_ctrl_get_direction_age(unsigned char index) {
    uint32_t age;
    if(index>=4 || !(direction_seen&(1u<<index))) return 255;
    age=(uint32_t)(event_queue_time()-direction_time[index])/100u;
    return age>254u ? 254u : (uint8_t)age;
}
unsigned int antenna_ctrl_get_direction(unsigned char index) { return index<4 ? current_antennas.antenna_direction[index] : 0; }
void antenna_ctrl_set_flags(unsigned char value,unsigned char index) { if(index<4) current_antennas.antenna_flag[index]=value; }
unsigned char antenna_ctrl_get_flags(unsigned char index) { return index<4 ? current_antennas.antenna_flag[index] : 0; }
unsigned int antenna_ctrl_get_start_heading(unsigned char index) { return index<4 ? current_antennas.rotator_min_heading[index] : 0; }
unsigned int antenna_ctrl_get_max_rotation(unsigned char index) { return index<4 ? current_antennas.rotator_max_rotation[index] : 0; }
unsigned char antenna_ctrl_get_sub_menu_type(unsigned char index) { return index<4 ? current_antennas.sub_menu_type[index] : 0; }
unsigned char antenna_ctrl_get_rotator_flags(unsigned char index) { return index<4 ? current_antennas.rotator_flags[index] : 0; }
void antenna_ctrl_set_rotator_flags(unsigned char index,unsigned char value) { if(index<4) current_antennas.rotator_flags[index]=value; }
