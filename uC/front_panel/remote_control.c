/*! \file front_panel/remote_control.c
 *  \brief Remote control of the openASC box
 *  \ingroup front_panel_group
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2011-08-15
 *  \code #include "front_panel/remote_control.c" \endcode
 */
//    Copyright (C) 2011  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <stdio.h>
#include <stdlib.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <string.h>
#include <avr/pgmspace.h>

#include "../global.h"
#include "event_handler.h"
#include "remote_control.h"
#include "display_handler.h"
#include "antenna_ctrl.h"
#include "band_ctrl.h"
#include "sub_menu.h"
#include "errors.h"
#include "radio_interface.h"
#include "led_control.h"
#include "../remote_commands.h"
#include "ethernet.h"
#include "computer_interface.h"

//! Flag that the remote control is active
#define FLAG_REMOTE_CONTROL_MODE_ACTIVE	0

static unsigned char ascii_comm_dev_addr[ETHERNET_SOCKET_COUNT];
static unsigned char sent_status[4]; /* Band, band-control mode, RX selection, TX/RX policy. */
void remote_control_reset_socket(unsigned char socket)
{ if(socket<ETHERNET_SOCKET_COUNT) ascii_comm_dev_addr[socket]=0; }
void remote_control_reset_connection(void) { memset(ascii_comm_dev_addr,0,sizeof ascii_comm_dev_addr); sent_status[0]=255; }
void remote_control_forward_terminal(unsigned char address,unsigned char length,unsigned char *data)
{
  uint8_t socket;
  if(!address || address==255) return;
  for(socket=0;socket<ETHERNET_SOCKET_COUNT;++socket)
    if(ascii_comm_dev_addr[socket]==address)
      ethernet_send_data(socket,REMOTE_COMMAND_TERMINAL_DATA,length,data);
}

/*! \brief Parses an ethernet remote command */
void remote_control_parse_command(unsigned char command, unsigned char length, char *data) {
  remote_control_parse_socket(0,command,length,data);
}
void remote_control_parse_socket(unsigned char socket,unsigned char command,unsigned char length,char *data) {
  uint8_t task=0;
  if (socket>=ETHERNET_SOCKET_COUNT || (length && !data)) return;
  switch (command) {
  case REMOTE_COMMAND_BUTTON_EVENT:
    if (length != 1) return;
    task=(uint8_t)data[0]; break;
  case REMOTE_COMMAND_KEYPAD_BUTTON_EVENT:
    if (length != 1 || (unsigned char)data[0] >= 21) return;
    task=ext_key_get_assignment((uint8_t)data[0]); break;
  case REMOTE_COMMAND_SET_NEW_BAND: if (length != 1 || (unsigned char)data[0] > BAND_MAX) return; break;
  case REMOTE_COMMAND_SET_BAND_MODE: if (length != 1 || (unsigned char)data[0] > BAND_CHANGE_MODE_AUTO) return; break;
  case REMOTE_COMMAND_FORCE_RESET: if (length || radio_get_ptt_status()) return; break;
  case REMOTE_COMMAND_TERMINAL_CONNECT: if (length != 1) return; break;
  case REMOTE_COMMAND_TERMINAL_DATA: if (length > BUS_MESSAGE_DATA_SIZE) return; break;
  case REMOTE_COMMAND_ROTATOR_SET_HEADING: if (length != 3 || (unsigned char)data[0] >= 4) return; break;
  case REMOTE_COMMAND_ROTATOR_STOP:
  case REMOTE_COMMAND_ROTATOR_TURN_CW:
  case REMOTE_COMMAND_ROTATOR_TURN_CCW: if (length != 1 || (unsigned char)data[0] >= 4) return; break;
  case REMOTE_COMMAND_SET_ARRAY_DIR:
    if (length != 2 || (unsigned char)data[0] >= 4 || (unsigned char)data[1] >= sub_menu_get_combination_count(data[0])) return;
    break;
  default: return;
  }
  /* A controlled restart can wait indefinitely for PTT or a link. Continue
   * accepting validated stops during that wait, while rejecting new actions. */
  if ((computer_interface_is_active() || (status.function_status & (1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) &&
      command!=REMOTE_COMMAND_ROTATOR_STOP && task!=EXT_CTRL_ROTATE_STOP) return;
  clear_screensaver_timer(); /* Direct rotator/band/terminal actions are user activity too. */
  switch(command) {
    case REMOTE_COMMAND_BUTTON_EVENT: 
    case REMOTE_COMMAND_KEYPAD_BUTTON_EVENT:
      event_process_task(task);
      break;
    case REMOTE_COMMAND_SET_NEW_BAND: {
      uint8_t band=(uint8_t)data[0],previous_mode=runtime_settings.band_change_mode;
      if(!radio_get_ptt_status() && main_band_change_ok(band)) {
        /* Apply the manual policy before loading routes: a CAT portion belongs
         * to the radio's band, which need not be the operator's chosen band. */
        if(band) main_set_band_change_mode(BAND_CHANGE_MODE_MANUAL);
        if(!main_set_new_band(band)) main_set_band_change_mode(previous_mode);
      } else if(!radio_get_ptt_status()) main_report_band_conflict(band);
      remote_control_send_status(); /* Also correct the GUI when a guard rejects the change. */
      break;
    }
    case REMOTE_COMMAND_SET_BAND_MODE:
      if(!radio_get_ptt_status()) main_set_band_change_mode((uint8_t)data[0]);
      remote_control_send_status();
      break;
    case REMOTE_COMMAND_FORCE_RESET:
      forceHardReset();
      break;
    case REMOTE_COMMAND_TERMINAL_CONNECT:
      ascii_comm_dev_addr[socket] = (uint8_t)data[0]==255 ? 0 : (uint8_t)data[0];
      break;
    case REMOTE_COMMAND_TERMINAL_DATA:
      if (ascii_comm_dev_addr[socket] != 0) {
        bus_add_tx_message(bus_get_address(), ascii_comm_dev_addr[socket],(1<<BUS_MESSAGE_FLAGS_NEED_ACK),BUS_CMD_ASCII_DATA,length,(unsigned char *)data);
      }
      break;
    case REMOTE_COMMAND_ROTATOR_SET_HEADING:
      #ifdef DEBUG_COMPUTER_USART_ENABLED
        printf("NEW HEADING[%i]: %i\r\n",data[0],(data[1]<<8)+data[2]);
      #endif

      if (length > 2)
        antenna_ctrl_rotate((uint8_t)data[0],((uint16_t)(uint8_t)data[1]<<8) | (uint8_t)data[2]);
      break;
    case REMOTE_COMMAND_ROTATOR_STOP:
      #ifdef DEBUG_COMPUTER_USART_ENABLED
        printf("STOP ROTATOR[%i]\r\n",data[0]);
      #endif
      antenna_ctrl_set_antenna_to_rotate(data[0]);
      antenna_ctrl_rotate_stop();
      break;
    case REMOTE_COMMAND_ROTATOR_TURN_CW:
      #ifdef DEBUG_COMPUTER_USART_ENABLED
        printf("TURN ROTATOR CW[%i]\r\n",data[0]);
      #endif
      antenna_ctrl_set_antenna_to_rotate(data[0]);
      antenna_ctrl_rotate_cw();
      break;
    case REMOTE_COMMAND_ROTATOR_TURN_CCW:
      #ifdef DEBUG_COMPUTER_USART_ENABLED
        printf("TURN ROTATOR CCW[%i]\r\n",data[0]);
      #endif
      antenna_ctrl_set_antenna_to_rotate(data[0]);
      antenna_ctrl_rotate_ccw();
      break;
    case REMOTE_COMMAND_SET_ARRAY_DIR:
      if (sub_menu_get_type(data[0]) == SUBMENU_VERT_ARRAY) {
        sub_menu_set_current_pos(data[0], data[1]);
        sub_menu_send_data_to_bus(data[0], data[1]);
        
        display_handler_repaint();
      }
      break;
    default:
      break;
  }
}

unsigned char remote_control_status_changed(void) {
  /* Selecting a different RX antenna does not change the RX-enabled LED.
   * Track the other status fields too, instead of waiting for the heartbeat. */
  return led_status_changed() || sent_status[0]!=status.selected_band ||
      sent_status[1]!=runtime_settings.band_change_mode || sent_status[2]!=status.selected_rx_antenna ||
      sent_status[3]!=main_get_txrx_enabled();
}

void remote_control_send_status(void) { remote_control_send_status_to(ETHERNET_BROADCAST_SOCKET); }
void remote_control_send_status_to(unsigned char socket) {
  unsigned char var[7] = {0};

  var[0] = led_get_ptt_status();
  var[1] = (led_get_status() >> 8) & 0xFF;
  var[2] = led_get_status() & 0xFF;
  var[3] = status.selected_band;
  var[4] = runtime_settings.band_change_mode;
	var[5] = status.selected_rx_antenna;
    var[6] = main_get_txrx_enabled(); /* Optional status flags: bit 0 allows TX/RX mode. */
  if(socket==ETHERNET_BROADCAST_SOCKET) {
    memcpy(sent_status,var+3,sizeof sent_status);
    led_status_clear();
  }

  ethernet_send_data(socket, REMOTE_COMMAND_STATUS, sizeof var, var);
}

void remote_control_send_rx_antennas(void) {
  unsigned char buff[25];
  
  char *rx_ant_name;
  
  for (unsigned char i=0;i<RX_ANT_MAX_COUNT;i++) {
    if (!antenna_ctrl_rx_exists(i+1u)) continue;
    rx_ant_name = antenna_ctrl_get_rx_antenna_name(i);
    
    buff[0] = i;  //Antenna index
    
    unsigned char length = antenna_ctrl_get_rx_antenna_name_length(i);
    if (length > RX_ANTENNA_NAME_LENGTH) length = RX_ANTENNA_NAME_LENGTH;
    for (unsigned char cnt=0;cnt<length;cnt++) {
      buff[1+cnt] = *(rx_ant_name+cnt);
    }
    
    ethernet_send_data(ETHERNET_BROADCAST_SOCKET,REMOTE_COMMAND_RX_ANT_INFO,length+1,buff);
  }
}
