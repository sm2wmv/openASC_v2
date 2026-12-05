/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Legacy setup command ABI retained.
 */
#include <string.h>
#include "configuration.h"
#include "antenna_ctrl.h"
#include "band_ctrl.h"
#include "sub_menu.h"
#include "radio_interface.h"
#include "sequencer.h"
#include "eeprom.h"
#include "route_codec.h"
#include "../config_readback.h"
static uint8_t rotator_repeat_band, rotator_repeat_address, rotator_repeats;
void configuration_reset(void) { rotator_repeats=0; }
static uint16_t word(const uint8_t *data) { return ((uint16_t)data[0]<<8)|data[1]; }
static uint8_t variable(uint8_t n,const uint8_t *d,uint8_t prefix,uint8_t maximum)
{ return n>=prefix && d[prefix-1]<=maximum && n==prefix+d[prefix-1]; }
static void text_field(void *target,uint8_t capacity,const uint8_t *data,uint8_t length)
{ memset(target,0,capacity); if(length) memcpy(target,data,length); }
static uint8_t antenna(uint8_t n,const uint8_t *d)
{
    struct_antenna *a=antenna_ctrl_get_antenna_ptr();
    uint8_t i;
    switch(d[0]) {
    case 1: /* Save the assembled zero-based band and its tagged submenus. */
        if(n!=2 || d[1]>=BAND_MAX) return 0;
        a->struct_size=sizeof *a; eeprom_save_ant_structure(d[1]+1u,a);
        for(i=0;i<4;++i) {
            if(a->sub_menu_type[i]==SUBMENU_VERT_ARRAY) {
                struct_sub_menu_array *p=sub_menu_get_array_ptr(i); p->struct_size=sizeof *p;
                eeprom_save_ant_sub_menu_array_structure(d[1]+1u,i,p);
            } else if(a->sub_menu_type[i]==SUBMENU_STACK) {
                struct_sub_menu_stack *p=sub_menu_get_stack_ptr(i); p->struct_size=sizeof *p;
                eeprom_save_ant_sub_menu_stack_structure(d[1]+1u,i,p);
            }
        }
        if(!eeprom_is_healthy()) return 0;
        memset(a,0,sizeof *a); return 1;
    case 2:
        if(!variable(n,d,4,ANTENNA_TEXT_SIZE) || d[1]>=BAND_MAX || d[2]>=4) return 0;
        text_field(a->antenna_text[d[2]],ANTENNA_TEXT_SIZE,d+4,d[3]); a->antenna_text_length[d[2]]=d[3]; return 1;
    case 3:
        if(n!=5) return 0;
        for(i=1;i<5;++i) if(d[i]!=SUBMENU_NONE && d[i]!=SUBMENU_VERT_ARRAY && d[i]!=SUBMENU_STACK) return 0;
        for(i=0;i<4;++i) { memset(sub_menu_get_array_ptr(i),0,sizeof(struct_sub_menu_array)); a->sub_menu_type[i]=d[i+1]; }
        return 1;
    case 4:
        if(n!=6 || d[1]>=BAND_MAX) return 0;
        memcpy(a->antenna_flag,d+2,4); return 1;
    case 5:
        if(n!=3) return 0;
        a->antenna_comb_allowed=word(d+1); return 1;
    case 6:
        if(!variable(n,d,3,ANTENNA_OUTPUT_COMB_SIZE) || d[1]>=15 || !route_valid(d+3,d[2],ANTENNA_OUTPUT_COMB_SIZE)) return 0;
        text_field(a->antenna_comb_output_str[d[1]],ANTENNA_OUTPUT_COMB_SIZE,d+3,d[2]); a->antenna_output_length[d[1]]=d[2]; return 1;
    case 7:
        if(n!=26 || d[1]>=BAND_MAX) return 0;
        for(i=0;i<4;++i) { const uint8_t *p=d+2+6*i; a->rotator_addr[i]=p[0]; a->rotator_sub_addr[i]=p[1]; a->rotator_max_rotation[i]=word(p+2); a->rotator_min_heading[i]=word(p+4); }
        /* Old Configurator versions resend this header for leading antennas
         * without a submenu. Remember only the validated redundant prefix;
         * never decode missing bytes from a previous receive buffer. */
        rotator_repeat_band=d[1]; rotator_repeat_address=d[2];
        for(i=0;i<4 && a->sub_menu_type[i]==SUBMENU_NONE;++i) {}
        rotator_repeats=i;
        return 1;
    case 8:
        if(n!=3 || d[1]>=BAND_MAX || (d[2]>=4 && d[2]!=255)) return 0;
        a->default_antenna=d[2]; return 1;
    case 9:
        if(n!=3 || d[1]>=4) return 0;
        if(a->sub_menu_type[d[1]]==SUBMENU_VERT_ARRAY && d[2]<=8) { sub_menu_get_array_ptr(d[1])->direction_count=d[2]; return 1; }
        if(a->sub_menu_type[d[1]]==SUBMENU_STACK && d[2]<=6) { sub_menu_get_stack_ptr(d[1])->comb_count=d[2]; return 1; }
        return 0;
    case 10: case 11: {
        uint8_t *target, capacity;
        if(n<4 || d[1]>=4) return 0;
        if(a->sub_menu_type[d[1]]==SUBMENU_VERT_ARRAY && d[2]<8) {
            struct_sub_menu_array *p=sub_menu_get_array_ptr(d[1]);
            capacity=d[0]==10 ? SUB_MENU_ARRAY_NAME_SIZE : SUB_MENU_ARRAY_STR_SIZE;
            target=d[0]==10 ? p->direction_name[d[2]] : p->output_str_dir[d[2]];
        } else if(a->sub_menu_type[d[1]]==SUBMENU_STACK && d[2]<6) {
            struct_sub_menu_stack *p=sub_menu_get_stack_ptr(d[1]);
            capacity=d[0]==10 ? SUB_MENU_STACK_NAME_SIZE : SUB_MENU_STACK_STR_SIZE;
            target=d[0]==10 ? p->comb_name[d[2]] : p->output_str_comb[d[2]];
        } else return 0;
        if(!variable(n,d,4,capacity) || (d[0]==11 && !route_valid(d+4,d[3],capacity))) return 0;
        text_field(target,capacity,d+4,d[3]);
        if(d[0]==11) {
            if(a->sub_menu_type[d[1]]==SUBMENU_VERT_ARRAY) sub_menu_get_array_ptr(d[1])->output_str_dir_length[d[2]]=d[3];
            else sub_menu_get_stack_ptr(d[1])->output_str_comb_length[d[2]]=d[3];
        }
        return 1;
    }
    default: return 0;
    }
}
static uint8_t rx_antenna(uint8_t n,const uint8_t *d)
{
    struct_rx_antennas *a=antenna_ctrl_get_rx_antenna_ptr();
    switch(d[0]) {
    case 1:
        if(!variable(n,d,4,RX_ANTENNA_NAME_LENGTH) || d[2]>=RX_ANT_MAX_COUNT) return 0;
        text_field(a->name[d[2]],RX_ANTENNA_NAME_LENGTH,d+4,d[3]); a->name_length[d[2]]=d[3]; return 1;
    case 2:
        if(!variable(n,d,3,RX_ANTENNA_OUTPUT_STR_LENGTH) || d[1]>=RX_ANT_MAX_COUNT || !route_valid(d+3,d[2],RX_ANTENNA_OUTPUT_STR_LENGTH)) return 0;
        text_field(a->output_str[d[1]],RX_ANTENNA_OUTPUT_STR_LENGTH,d+3,d[2]); a->output_length[d[1]]=d[2]; return 1;
    case 3:
        if(!variable(n,d,3,RX_ANTENNA_BAND_OUTPUT_STR_LENGTH) || d[1]>=4 || !route_valid(d+3,d[2],RX_ANTENNA_BAND_OUTPUT_STR_LENGTH)) return 0;
        text_field(a->band_output_str[d[1]],RX_ANTENNA_BAND_OUTPUT_STR_LENGTH,d+3,d[2]); a->band_output_length[d[1]]=d[2]; return 1;
    case 7:
        if(n!=1 && n!=2) return 0; /* Legacy sender includes an unused zero. */
        a->struct_size=sizeof *a; eeprom_save_rx_ant_structure(a); return eeprom_is_healthy();
    default: return 0;
    }
}
static uint8_t band(uint8_t n,const uint8_t *d)
{
    struct_band *b=band_ctrl_get_band_ptr();
    if(n<2 || d[1]>=BAND_MAX) return 0;
    switch(d[0]) {
    case 1:
        if(n!=10) return 0;
        b->low_portion_low_limit=word(d+2); b->low_portion_high_limit=word(d+4);
        b->high_portion_low_limit=word(d+6); b->high_portion_high_limit=word(d+8); return 1;
    case 2: case 3:
        if(!variable(n,d,3,BAND_OUTPUT_STR_SIZE) || !route_valid(d+3,d[2],BAND_OUTPUT_STR_SIZE)) return 0;
        if(d[0]==2) { text_field(b->band_low_output_str,BAND_OUTPUT_STR_SIZE,d+3,d[2]); b->band_low_output_str_length=d[2]; }
        else { text_field(b->band_high_output_str,BAND_OUTPUT_STR_SIZE,d+3,d[2]); b->band_high_output_str_length=d[2]; }
        return 1;
    case 4:
        if(n!=4) return 0;
        b->band_lock_conf=word(d+2); return 1;
    case 7:
        if(n!=2) return 0;
        b->struct_size=sizeof *b; eeprom_save_band_data(d[1]+1u,b);
        if(!eeprom_is_healthy()) return 0;
        memset(b,0,sizeof *b); return 1;
    default: return 0;
    }
}
static uint8_t settings(uint8_t n,const uint8_t *d)
{
    struct_setting *s=main_get_settings_ptr();
    uint8_t i;
    switch(d[0]) {
    case 1:
        if(n!=4 || !d[1] || d[1]==255 || d[3]>1 || (d[3] && d[1]>=d[2])) return 0;
        s->network_address=d[1]; s->network_device_count=d[2]; s->network_device_is_master=d[3]; return 1;
    case 2:
        if(n!=50) return 0;
        for(i=0;i<9;++i) { s->powermeter_address[i]=d[1+i]; s->powermeter_vswr_limit[i]=word(d+10+2*i); s->powermeter_ref_power_limit[i]=word(d+28+2*i); }
        s->powermeter_update_rate_text=word(d+46); s->powermeter_update_rate_bargraph=word(d+48); return 1;
    case 3:
        if(n!=9 || d[1]>7) return 0;
        s->ptt_interlock_input=d[1]; s->amp_ctrl_enabled=d[2]; s->amp_addr=d[3]; s->amp_sub_addr=d[4];
        s->amp_func_conf=((uint16_t)d[6]<<8)|d[5]; s->amp_band_seg_count=d[7]; s->status_field_index=d[8]; return 1;
    case 4:
        if(n!=25) return 0;
        memcpy(s->ext_key_assignments,d+1,21); s->aux1_button_func=d[22]; s->aux2_button_func=d[23]; s->aux_led_func=d[24]; return 1;
    case 5:
        if(n!=16 || d[15]>1) return 0;
        memcpy(s->ethernet_ip_addr,d+1,4); memcpy(s->ethernet_submask,d+5,4); memcpy(s->ethernet_gateway,d+9,4);
        s->ethernet_port=word(d+13); s->ethernet_local_mode=d[15]; runtime_settings.ethernet_local_mode=d[15]; return 1;
    case 7:
        if(n!=1) return 0;
        s->struct_size=sizeof *s; eeprom_save_settings_structure(s); return eeprom_is_healthy();
    case 6:
        if(n!=3 && n!=4) return 0;
        if(n==4 && (!d[3] || d[3]>CONFIG_METER_BAR_SAMPLES_MAX)) return 0;
        /* The earlier peak-hold command has no averaging byte. */
        eeprom_save_meter_settings(d[1],d[2],n==4 ? d[3] : CONFIG_METER_BAR_SAMPLES_DEFAULT);
        return eeprom_is_healthy();
    case 8: {
        uint16_t scales[CONFIG_METER_SCALE_BANDS];
        if(n!=1+2*CONFIG_METER_SCALE_BANDS) return 0;
        for(i=0;i<CONFIG_METER_SCALE_BANDS;++i) scales[i]=word(d+1+2*i);
        eeprom_save_meter_scales(scales); return eeprom_is_healthy();
    }
    case 9:
        if(n!=2 || d[1]>1) return 0;
        eeprom_save_txrx_enabled(d[1]); return eeprom_is_healthy();
    default: return 0;
    }
}
uint8_t configuration_apply(uint8_t command,uint8_t length,const uint8_t *data)
{
    if(command==0x11 && length==3 && data && data[0]==7) {
        if(rotator_repeats && data[1]==rotator_repeat_band && data[2]==rotator_repeat_address) {
            --rotator_repeats; return 1;
        }
        rotator_repeats=0; return 0;
    }
    rotator_repeats=0;
    if(command==0x12) { if(length) return 0; eeprom_create_table(); eeprom_read_table(); return eeprom_is_healthy(); }
    if(!length || !data) return 0;
    switch(command) {
    case 0x11: return antenna(length,data);
    case 0x13: return rx_antenna(length,data);
    case 0x15: return settings(length,data);
    case 0x16: return band(length,data);
    case 0x14: {
        struct_radio_settings *r=radio_settings_get_ptr();
        if(data[0]==3) {
            if(length!=2 || data[1]>1) return 0;
            eeprom_save_radio_poll_policy(data[1]); return eeprom_is_healthy();
        }
        if(data[0]==1 && length==1) { r->struct_size=sizeof *r; eeprom_save_radio_settings_structure(r); return eeprom_is_healthy(); }
        /* Legacy Qt sends ten bytes although only nine are initialized.
         * Zero stop bits historically selects the hardware's one-stop-bit mode. */
        if(data[0]!=2 || (length!=9 && length!=10) || data[1]>RADIO_MODEL_MAX || data[2]>RADIO_INTERFACE_BCD || data[3]>1 || data[4]>RADIO_SERIAL_BAUDRATE_57600 || data[5]>2) return 0;
        r->radio_model=data[1]; r->interface_type=data[2]; r->cat_enabled=data[3]; r->baudrate=data[4]; r->stopbits=data[5]; r->civ_addr=data[6]; r->poll_interval=data[7]; r->ptt_input=data[8]; return 1;
    }
    case 0x18: {
        struct_ptt *p=sequencer_get_ptt_ptr();
        struct_ptt_sequencer *target;
        if(data[0]==1 && length==1) { p->struct_size=sizeof *p; eeprom_save_ptt_data(p); return eeprom_is_healthy(); }
        if(length!=10 || data[0]<2 || data[0]>4 || data[8]>7) return 0;
        target=data[0]==2 ? &p->footswitch : (data[0]==3 ? &p->computer : &p->radio_sense);
        memcpy(target,data+1,sizeof *target);
        if(data[0]==2) p->ptt_input=data[9]; else p->ptt_input|=data[9];
        return 1;
    }
    default: return 0;
    }
}
