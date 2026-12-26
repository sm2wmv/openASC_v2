/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Versioned EEPROM layout; WMV bus protocol unchanged.
 */
#include <string.h>
#include <stddef.h>
#include <avr/eeprom.h>
#include "eeprom.h"
#include "eeprom_m24.h"
#include "../config_readback.h"
static struct_eeprom_table eeprom_table;
static unsigned char storage_fault;
static unsigned char cached_lock_band;
static uint16_t cached_lock_conf;
#include "eeprom_layout.h"
unsigned char eeprom_is_healthy(void) { return !storage_fault; }
unsigned char eeprom_read_startup_byte(void) { return eeprom_read_byte((const unsigned char *)EEPROM_STARTUP_BYTE_ADDR); }
void eeprom_write_startup_byte(unsigned char value) { eeprom_update_byte((unsigned char *)EEPROM_STARTUP_BYTE_ADDR, value); }
static void read_record(unsigned int address, void *data, unsigned int size)
{
    if (!data) { storage_fault = 1; return; }
    memset(data, 0, size);
    if (storage_fault) return;
    if (eeprom_m24_read_block(address, size, data)) storage_fault = 1;
}
static void write_record(unsigned int address, const void *data, unsigned int size)
{
    if (storage_fault) return;
    if (!data || eeprom_m24_update_block(address, size, data)) storage_fault = 1;
}
static unsigned char valid_band(unsigned char band) { return band >= 1 && band <= BAND_MAX; }
static void segment_tune_record(unsigned char *data)
{
    read_record(SEGMENT_TUNE_ADDRESS,data,CONFIG_SEGMENT_TUNE_RECORD_SIZE);
    if(!config_segment_tune_valid(data)) {
        if((data[0]==CONFIG_SEGMENT_TUNE_RECORD_SIZE && (!data[1] || data[2]==1)) ||
           (!data[1] && data[2]==1)) storage_fault=1;
        config_segment_tune_encode(data,0);
    }
}
unsigned char eeprom_get_segment_tune(unsigned char band)
{
    unsigned char data[CONFIG_SEGMENT_TUNE_RECORD_SIZE];
    if(!valid_band(band)) return 0;
    segment_tune_record(data); return data[2+band];
}
void eeprom_save_segment_tune(const unsigned char *masks)
{
    unsigned char data[CONFIG_SEGMENT_TUNE_RECORD_SIZE];
    config_segment_tune_encode(data,masks);
    if(config_segment_tune_valid(data)) write_record(SEGMENT_TUNE_ADDRESS,data,sizeof data);
}
static void radio_features_record(unsigned char *data)
{
    read_record(RADIO_FEATURES_ADDRESS,data,CONFIG_RADIO_FEATURES_RECORD_SIZE);
    if(!config_radio_features_valid(data)) {
        /* Missing extensions on older firmware default off. A recognizable
         * but corrupt safety policy must not silently release its inhibit. */
        /* Two matching header bytes also recognize a damaged third byte. */
        if((data[0]==CONFIG_RADIO_FEATURES_RECORD_SIZE && (!data[1] || data[2]==1)) ||
           (!data[1] && data[2]==1)) storage_fault=1;
        config_radio_features_encode(data,0,0,CONFIG_SEGMENT_SECONDS_DEFAULT,0);
    }
}
void eeprom_get_radio_features(unsigned char *enabled,unsigned char *frequency_seconds,unsigned char *segment_seconds)
{
    unsigned char data[CONFIG_RADIO_FEATURES_RECORD_SIZE];
    radio_features_record(data); *enabled=data[3]; *frequency_seconds=data[4]; *segment_seconds=data[5];
}
unsigned char eeprom_get_band_power(unsigned char band)
{
    unsigned char data[CONFIG_RADIO_FEATURES_RECORD_SIZE];
    if(!valid_band(band)) return 0;
    radio_features_record(data); return data[5+band];
}
/* Reuse the read buffer on menu edits. The encoder can keep the per-band
 * watts in place while updating the header and checksum. */
static void store_radio_features(unsigned char *data,unsigned char enabled,unsigned char frequency_seconds,
                                 unsigned char segment_seconds,const unsigned char *watts)
{
    config_radio_features_encode(data,enabled,frequency_seconds,segment_seconds,watts);
    if(config_radio_features_valid(data)) write_record(RADIO_FEATURES_ADDRESS,data,CONFIG_RADIO_FEATURES_RECORD_SIZE);
}
void eeprom_save_radio_features(unsigned char enabled,unsigned char frequency_seconds,unsigned char segment_seconds,const unsigned char *watts)
{
    unsigned char data[CONFIG_RADIO_FEATURES_RECORD_SIZE];
    store_radio_features(data,enabled,frequency_seconds,segment_seconds,watts);
}
void eeprom_set_radio_power_enabled(unsigned char enabled)
{
    unsigned char data[CONFIG_RADIO_FEATURES_RECORD_SIZE];
    radio_features_record(data); store_radio_features(data,!!enabled,data[4],data[5],data+6);
}
void eeprom_set_band_power(unsigned char band,unsigned char watts)
{
    unsigned char data[CONFIG_RADIO_FEATURES_RECORD_SIZE];
    if(!valid_band(band) || watts>CONFIG_RADIO_POWER_MAX) return;
    radio_features_record(data); data[5+band]=watts;
    store_radio_features(data,data[3],data[4],data[5],data+6);
}
static void cat_options_record(unsigned char *data)
{
    read_record(CAT_OPTIONS_ADDRESS,data,CONFIG_CAT_OPTIONS_RECORD_SIZE);
    if(!config_cat_options_valid(data)) config_cat_options_encode(data,0,0);
}
unsigned char eeprom_get_rx_preamp(void)
{
    unsigned char data[CONFIG_CAT_OPTIONS_RECORD_SIZE];
    cat_options_record(data); return data[3]&3u;
}
unsigned char eeprom_get_cat_usb(void)
{
    unsigned char data[CONFIG_CAT_OPTIONS_RECORD_SIZE];
    cat_options_record(data); return (data[3]>>2)&1u;
}
void eeprom_save_cat_options(unsigned char mode,unsigned char usb)
{
    unsigned char data[CONFIG_CAT_OPTIONS_RECORD_SIZE];
    config_cat_options_encode(data,mode,usb); write_record(CAT_OPTIONS_ADDRESS,data,sizeof data);
}
void eeprom_set_rx_preamp(unsigned char mode)
{
    unsigned char data[CONFIG_CAT_OPTIONS_RECORD_SIZE];
    if(mode>CONFIG_RX_PREAMP_MAX) return;
    cat_options_record(data); eeprom_save_cat_options(mode,(data[3]>>2)&1u);
}
static void txrx_policy_record(unsigned char *data)
{
    read_record(TXRX_POLICY_ADDRESS,data,CONFIG_TXRX_POLICY_RECORD_SIZE);
    if(!config_txrx_policy_valid(data)) config_txrx_policy_encode(data,CONFIG_TXRX_ENABLED_DEFAULT);
}
unsigned char eeprom_get_txrx_enabled(void)
{
    unsigned char data[CONFIG_TXRX_POLICY_RECORD_SIZE];
    txrx_policy_record(data); return data[3]&1u;
}
unsigned char eeprom_get_sk3w_buttons(void)
{
    unsigned char data[CONFIG_TXRX_POLICY_RECORD_SIZE];
    txrx_policy_record(data); return (data[3]>>1)&1u;
}
unsigned char eeprom_get_allow_band_followers(void)
{
    unsigned char data[CONFIG_TXRX_POLICY_RECORD_SIZE];
    txrx_policy_record(data); return (data[3] >> 2) & 1u;
}
void eeprom_save_button_policy(unsigned char txrx,unsigned char sk3w,unsigned char allow_followers)
{
    unsigned char data[CONFIG_TXRX_POLICY_RECORD_SIZE];
    config_button_policy_encode(data,txrx,sk3w,allow_followers);
    write_record(TXRX_POLICY_ADDRESS,data,sizeof data);
}
void eeprom_save_txrx_enabled(unsigned char enabled)
{
    unsigned char data[CONFIG_TXRX_POLICY_RECORD_SIZE];
    config_txrx_policy_encode(data,enabled);
    write_record(TXRX_POLICY_ADDRESS,data,sizeof data);
}
static void meter_scales_record(unsigned char *data)
{
    read_record(METER_SCALES_ADDRESS,data,CONFIG_METER_SCALE_RECORD_SIZE);
    if(data[0]!=CONFIG_METER_SCALE_RECORD_SIZE || !config_meter_scales_valid(data)) config_meter_scales_encode(data,0);
}
unsigned int eeprom_get_meter_scale(unsigned char band)
{
    unsigned char data[CONFIG_METER_SCALE_RECORD_SIZE];
    if(!valid_band(band)) return 0;
    meter_scales_record(data); return config_meter_scale_value(data,band-1u);
}
void eeprom_save_meter_scales(const uint16_t *scales)
{
    unsigned char data[CONFIG_METER_SCALE_RECORD_SIZE];
    config_meter_scales_encode(data,scales);
    write_record(METER_SCALES_ADDRESS,data,sizeof data);
}
static void radio_policy_record(unsigned char *data)
{
    read_record(RADIO_POLICY_ADDRESS,data,CONFIG_RADIO_POLICY_RECORD_SIZE);
    if(!config_radio_policy_valid(data)) config_radio_policy_encode(data,CONFIG_RADIO_NO_POLL_TX_DEFAULT);
}
unsigned char eeprom_get_radio_poll_policy(void)
{
    unsigned char data[CONFIG_RADIO_POLICY_RECORD_SIZE];
    radio_policy_record(data); return data[3];
}
void eeprom_save_radio_poll_policy(unsigned char no_poll_tx)
{
    unsigned char data[CONFIG_RADIO_POLICY_RECORD_SIZE];
    config_radio_policy_encode(data,no_poll_tx);
    write_record(RADIO_POLICY_ADDRESS,data,sizeof data);
}
static void meter_record(unsigned char *data)
{
    read_record(METER_SETTINGS_ADDRESS,data,CONFIG_METER_RECORD_SIZE);
    if(!config_meter_valid(data))
        config_meter_encode(data,CONFIG_METER_HOLD_DEFAULT,CONFIG_METER_HOLD_DEFAULT,CONFIG_METER_BAR_SAMPLES_DEFAULT);
}
void eeprom_get_meter_settings(unsigned char *text,unsigned char *marker,unsigned char *samples)
{
    unsigned char data[CONFIG_METER_RECORD_SIZE];
    meter_record(data); *text=data[3]; *marker=data[4]; *samples=config_meter_samples(data);
}
void eeprom_save_meter_settings(unsigned char text,unsigned char marker,unsigned char samples)
{
    unsigned char data[CONFIG_METER_RECORD_SIZE];
    config_meter_encode(data,text,marker,samples);
    write_record(METER_SETTINGS_ADDRESS,data,sizeof data);
}
static unsigned int submenu_address(unsigned char band, unsigned char antenna)
{
    if (!valid_band(band) || antenna >= 4) return 0;
    switch (antenna) {
    case 0: return eeprom_table.antenna1_sub_menu[band-1];
    case 1: return eeprom_table.antenna2_sub_menu[band-1];
    case 2: return eeprom_table.antenna3_sub_menu[band-1];
    default: return eeprom_table.antenna4_sub_menu[band-1];
    }
}
void eeprom_read_table(void)
{
    unsigned char i;
    cached_lock_band=0;
    storage_fault = 0;
    read_record(0, &eeprom_table, sizeof eeprom_table);
    if (eeprom_table.struct_size != sizeof eeprom_table) storage_fault = 1;
    /* Only the current layout is accepted; old layouts require configuration. A damaged pointer
     * must not redirect a valid configuration write into another record. The
     * unused RX submenu pointers had no defined legacy values; ignore them. */
    for (i=0; i<BAND_MAX; ++i) {
        if (eeprom_table.antenna[i] != EEPROM_ANTENNA_BASE+512u*i ||
            eeprom_table.band[i] != EEPROM_BAND_BASE+128u*i ||
            eeprom_table.antenna1_sub_menu[i] != EEPROM_SUBMENU_BASE+1024u*i ||
            eeprom_table.antenna2_sub_menu[i] != (EEPROM_SUBMENU_BASE+256u)+1024u*i ||
            eeprom_table.antenna3_sub_menu[i] != (EEPROM_SUBMENU_BASE+512u)+1024u*i ||
            eeprom_table.antenna4_sub_menu[i] != (EEPROM_SUBMENU_BASE+768u)+1024u*i) storage_fault=1;
    }
    if (eeprom_table.rx_antennas != EEPROM_RX_BASE || eeprom_table.radio_settings != EEPROM_RADIO_BASE ||
        eeprom_table.struct_ptt != EEPROM_PTT_BASE || eeprom_table.settings != EEPROM_SETTINGS_BASE ||
        eeprom_table.runtime_settings != EEPROM_RUNTIME_BASE) storage_fault=1;
}
void eeprom_create_table(void)
{
    unsigned char i,reset_runtime=storage_fault || eeprom_table.struct_size!=sizeof eeprom_table;
    cached_lock_band=0;
    storage_fault=0; /* Explicit setup/recovery command permits rebuilding the table. */
    memset(&eeprom_table, 0, sizeof eeprom_table);
    eeprom_table.struct_size = sizeof eeprom_table;
    for (i = 0; i < BAND_MAX; ++i) {
        eeprom_table.antenna[i] = EEPROM_ANTENNA_BASE + 512u * i;
        eeprom_table.band[i] = EEPROM_BAND_BASE + 128u * i;
        eeprom_table.antenna1_sub_menu[i] = EEPROM_SUBMENU_BASE + 1024u * i;
        eeprom_table.antenna2_sub_menu[i] = (EEPROM_SUBMENU_BASE+256u) + 1024u * i;
        eeprom_table.antenna3_sub_menu[i] = (EEPROM_SUBMENU_BASE+512u) + 1024u * i;
        eeprom_table.antenna4_sub_menu[i] = (EEPROM_SUBMENU_BASE+768u) + 1024u * i;
    }
    eeprom_table.rx_antennas = EEPROM_RX_BASE;
    eeprom_table.radio_settings = EEPROM_RADIO_BASE;
    eeprom_table.struct_ptt = EEPROM_PTT_BASE;
    eeprom_table.settings = EEPROM_SETTINGS_BASE;
    eeprom_table.runtime_settings = EEPROM_RUNTIME_BASE;
    write_record(0, &eeprom_table, sizeof eeprom_table);
    eeprom_save_segment_tune(0); /* Every configuration starts with tuning off. */
    if(reset_runtime) {
        struct_runtime_settings initial;
        memset(&initial,0,sizeof initial); initial.lcd_backlight_value=20;
        initial.radio_ptt_output=initial.amplifier_ptt_output=1;
        eeprom_save_runtime_settings(&initial);
    }
}
void eeprom_get_antenna_data(struct_antenna *data, unsigned char band)
{
    if (!valid_band(band)) { memset(data, 0, sizeof *data); return; }
    read_record(eeprom_table.antenna[band-1], data, sizeof *data);
}
void eeprom_get_band_data(unsigned char band, struct_band *data)
{
    if(!data) { storage_fault=1; return; }
    if (!valid_band(band)) { memset(data, 0, sizeof *data); return; }
    read_record(eeprom_table.band[band-1], data, sizeof *data);
    /* A v6-11 record occupies the same slot. Never use the unwritten tail as
     * a relay route, even if a damaged old count happens to select S6. */
    if(data->struct_size==CONFIG_FIVE_SEGMENT_BAND_SIZE && data->segment_count<=5) {
        memset(&data->segments[5],0,sizeof data->segments[5]);
        data->struct_size=sizeof *data;
    } else if(data->struct_size!=sizeof *data || data->segment_count>BAND_SEGMENT_MAX) {
        memset(data,0,sizeof *data);
        storage_fault=1;
    }
}
unsigned int eeprom_get_band_lock_conf(unsigned char band)
{
    if(!valid_band(band) || storage_fault) return 0;
    if(cached_lock_band!=band) {
        /* Band permission checks need only this field. Peer occupancy is still
         * checked on every request; only immutable configuration is cached. */
        read_record(eeprom_table.band[band-1]+offsetof(struct_band,band_lock_conf),
                    &cached_lock_conf,sizeof cached_lock_conf);
        cached_lock_band=storage_fault ? 0 : band;
    }
    return storage_fault ? 0 : cached_lock_conf;
}
void eeprom_save_ant_structure(unsigned char band, struct_antenna *data)
{ if (valid_band(band)) write_record(eeprom_table.antenna[band-1], data, sizeof *data); }
void eeprom_save_band_data(unsigned char band, struct_band *data)
{
    if(!valid_band(band)) return;
    if(cached_lock_band==band) cached_lock_band=0;
    write_record(eeprom_table.band[band-1],data,sizeof *data);
}

#define RECORD_ACCESS(getter, setter, type, field) \
    void getter(type *data) { read_record(eeprom_table.field, data, sizeof *data); } \
    void setter(type *data) { write_record(eeprom_table.field, data, sizeof *data); }
RECORD_ACCESS(eeprom_get_rx_antenna_data, eeprom_save_rx_ant_structure, struct_rx_antennas, rx_antennas)
RECORD_ACCESS(eeprom_get_settings_structure, eeprom_save_settings_structure, struct_setting, settings)
RECORD_ACCESS(eeprom_get_radio_settings_structure, eeprom_save_radio_settings_structure, struct_radio_settings, radio_settings)
RECORD_ACCESS(eeprom_get_ptt_data, eeprom_save_ptt_data, struct_ptt, struct_ptt)
RECORD_ACCESS(eeprom_get_runtime_settings, eeprom_save_runtime_settings, struct_runtime_settings, runtime_settings)

#define SUBMENU_ACCESS(kind, type) \
    void eeprom_get_ant_sub_menu_##kind##_structure(unsigned char band, unsigned char antenna, type *data) { \
        unsigned int address = submenu_address(band, antenna); \
        if (address) read_record(address, data, sizeof *data); else memset(data, 0, sizeof *data); \
    } \
    void eeprom_save_ant_sub_menu_##kind##_structure(unsigned char band, unsigned char antenna, type *data) { \
        unsigned int address = submenu_address(band, antenna); \
        if (address) write_record(address, data, sizeof *data); \
    }
SUBMENU_ACCESS(array, struct_sub_menu_array)
SUBMENU_ACCESS(stack, struct_sub_menu_stack)

/* These assertions run with the actual AVR ABI, not the host test ABI. */
#ifdef __AVR__
typedef char readback_settings_size[sizeof(struct_setting)==112 ? 1 : -1];
typedef char meter_extension_fits[METER_SETTINGS_ADDRESS==EEPROM_SETTINGS_BASE+sizeof(struct_setting) &&
    METER_SETTINGS_ADDRESS+CONFIG_METER_RECORD_SIZE<=METER_SCALES_ADDRESS ? 1 : -1];
typedef char readback_rx_size[sizeof(struct_rx_antennas)==357 ? 1 : -1];
typedef char readback_radio_size[sizeof(struct_radio_settings)==11 ? 1 : -1];
typedef char extensions_fit[METER_SCALES_ADDRESS+CONFIG_METER_SCALE_RECORD_SIZE<=RADIO_POLICY_ADDRESS &&
    RADIO_POLICY_ADDRESS+CONFIG_RADIO_POLICY_RECORD_SIZE<=TXRX_POLICY_ADDRESS &&
    TXRX_POLICY_ADDRESS+CONFIG_TXRX_POLICY_RECORD_SIZE<=CAT_OPTIONS_ADDRESS &&
    CAT_OPTIONS_ADDRESS+CONFIG_CAT_OPTIONS_RECORD_SIZE<=RADIO_FEATURES_ADDRESS &&
    RADIO_FEATURES_ADDRESS+CONFIG_RADIO_FEATURES_RECORD_SIZE<=SEGMENT_TUNE_ADDRESS &&
    SEGMENT_TUNE_ADDRESS+CONFIG_SEGMENT_TUNE_RECORD_SIZE<=EEPROM_RUNTIME_BASE ? 1 : -1];
typedef char layout_fits[EEPROM_SUBMENU_BASE+1024u*BAND_MAX==EEPROM_LAYOUT_END && EEPROM_LAYOUT_END<=32768u ? 1 : -1];
typedef char table_fits[sizeof(struct_eeprom_table)<=EEPROM_ANTENNA_BASE ? 1 : -1];
typedef char readback_ptt_size[sizeof(struct_ptt)==27 ? 1 : -1];
typedef char readback_antenna_size[sizeof(struct_antenna)==258 ? 1 : -1];
typedef char readback_band_size[sizeof(struct_band)==CONFIG_BAND_RECORD_SIZE &&
    offsetof(struct_band,segments[5])==CONFIG_FIVE_SEGMENT_BAND_SIZE &&
    sizeof(struct_band)<=128u && EEPROM_BAND_BASE+128u*BAND_MAX<=EEPROM_SETTINGS_BASE ? 1 : -1];
typedef char readback_array_size[sizeof(struct_sub_menu_array)==123 ? 1 : -1];
typedef char readback_stack_size[sizeof(struct_sub_menu_stack)==129 ? 1 : -1];
/* Version 6 exports packed AVR records. Fail the build if a field
 * moves, even when the overall record size happens to remain unchanged. */
#define READBACK_OFFSET(type,field,offset) \
    typedef char readback_##type##_##field[offsetof(type,field)==offset ? 1 : -1]
READBACK_OFFSET(struct_setting,network_address,2);
READBACK_OFFSET(struct_setting,ext_key_assignments,5);
READBACK_OFFSET(struct_setting,powermeter_address,26);
READBACK_OFFSET(struct_setting,powermeter_vswr_limit,37);
READBACK_OFFSET(struct_setting,powermeter_ref_power_limit,59);
READBACK_OFFSET(struct_setting,powermeter_update_rate_text,81);
READBACK_OFFSET(struct_setting,powermeter_update_rate_bargraph,83);
READBACK_OFFSET(struct_setting,ptt_interlock_input,86);
READBACK_OFFSET(struct_setting,aux1_button_func,87);
READBACK_OFFSET(struct_setting,aux_led_func,89);
READBACK_OFFSET(struct_setting,amp_ctrl_enabled,90);
READBACK_OFFSET(struct_setting,amp_func_conf,93);
READBACK_OFFSET(struct_setting,amp_band_seg_count,95);
READBACK_OFFSET(struct_setting,ethernet_ip_addr,96);
READBACK_OFFSET(struct_setting,ethernet_submask,100);
READBACK_OFFSET(struct_setting,ethernet_gateway,104);
READBACK_OFFSET(struct_setting,ethernet_port,108);
READBACK_OFFSET(struct_setting,status_field_index,111);
READBACK_OFFSET(struct_rx_antennas,name_length,2);
READBACK_OFFSET(struct_rx_antennas,name,14);
READBACK_OFFSET(struct_rx_antennas,output_length,170);
READBACK_OFFSET(struct_rx_antennas,output_str,182);
READBACK_OFFSET(struct_rx_antennas,band_output_length,302);
READBACK_OFFSET(struct_rx_antennas,band_output_str,307);
READBACK_OFFSET(struct_radio_settings,radio_model,2);
READBACK_OFFSET(struct_radio_settings,stopbits,5);
READBACK_OFFSET(struct_radio_settings,ptt_input,8);
READBACK_OFFSET(struct_radio_settings,poll_interval,9);
READBACK_OFFSET(struct_radio_settings,cat_enabled,10);
READBACK_OFFSET(struct_ptt,computer,2);
READBACK_OFFSET(struct_ptt,footswitch,10);
READBACK_OFFSET(struct_ptt,radio_sense,18);
READBACK_OFFSET(struct_ptt,ptt_input,26);
READBACK_OFFSET(struct_ptt_sequencer,active,7);
READBACK_OFFSET(struct_antenna,sub_menu_type,2);
READBACK_OFFSET(struct_antenna,antenna_text_length,6);
READBACK_OFFSET(struct_antenna,antenna_text,10);
READBACK_OFFSET(struct_antenna,antenna_flag,50);
READBACK_OFFSET(struct_antenna,antenna_comb_allowed,62);
READBACK_OFFSET(struct_antenna,antenna_output_length,64);
READBACK_OFFSET(struct_antenna,antenna_comb_output_str,79);
READBACK_OFFSET(struct_antenna,rotator_addr,229);
READBACK_OFFSET(struct_antenna,rotator_sub_addr,233);
READBACK_OFFSET(struct_antenna,rotator_max_rotation,237);
READBACK_OFFSET(struct_antenna,rotator_min_heading,245);
READBACK_OFFSET(struct_antenna,default_antenna,257);
READBACK_OFFSET(struct_band,band_lock_conf,2);
READBACK_OFFSET(struct_band,segment_count,4);
READBACK_OFFSET(struct_band,segments,5);
READBACK_OFFSET(struct_band_segment,length,4);
READBACK_OFFSET(struct_band_segment,outputs,5);
READBACK_OFFSET(struct_sub_menu_array,direction_count,2);
READBACK_OFFSET(struct_sub_menu_array,direction_name,3);
READBACK_OFFSET(struct_sub_menu_array,output_str_dir_length,35);
READBACK_OFFSET(struct_sub_menu_array,output_str_dir,43);
READBACK_OFFSET(struct_sub_menu_stack,comb_count,2);
READBACK_OFFSET(struct_sub_menu_stack,comb_name,3);
READBACK_OFFSET(struct_sub_menu_stack,output_str_comb_length,63);
READBACK_OFFSET(struct_sub_menu_stack,output_str_comb,69);
#undef READBACK_OFFSET
#endif
unsigned char eeprom_read_config_chunk(unsigned char kind,unsigned char index,
    unsigned int offset,unsigned char count,unsigned char *data)
{
    unsigned int address=0,size=config_read_size(kind);
    unsigned char header[2],type;
    if(storage_fault || !data || !count || count>CONFIG_READ_CHUNK ||
       offset>=size || count>size-offset) return 0;
    if(kind<=CONFIG_RECORD_PTT && index) return 0;
    switch(kind) {
    case CONFIG_RECORD_RADIO_FEATURES: {
        unsigned char record[CONFIG_RADIO_FEATURES_RECORD_SIZE];
        if(index) return 0;
        radio_features_record(record); memcpy(data,record+offset,count); return eeprom_is_healthy();
    }
    case CONFIG_RECORD_SEGMENT_TUNE: {
        unsigned char record[CONFIG_SEGMENT_TUNE_RECORD_SIZE];
        if(index) return 0;
        segment_tune_record(record); memcpy(data,record+offset,count); return eeprom_is_healthy();
    }
    case CONFIG_RECORD_CAT_OPTIONS: {
        unsigned char record[CONFIG_CAT_OPTIONS_RECORD_SIZE];
        if(index || offset+count>sizeof record) return 0;
        cat_options_record(record); memcpy(data,record+offset,count); return eeprom_is_healthy();
    }
    case CONFIG_RECORD_TXRX_POLICY: {
        unsigned char record[CONFIG_TXRX_POLICY_RECORD_SIZE];
        if(index) return 0;
        txrx_policy_record(record);
        if(storage_fault) return 0;
        memcpy(data,record+offset,count); return 1;
    }
    case CONFIG_RECORD_METER_SCALES: {
        unsigned char record[CONFIG_METER_SCALE_RECORD_SIZE];
        if(index) return 0;
        meter_scales_record(record);
        if(storage_fault) return 0;
        memcpy(data,record+offset,count); return 1;
    }
    case CONFIG_RECORD_RADIO_POLICY: {
        unsigned char record[CONFIG_RADIO_POLICY_RECORD_SIZE];
        if(index) return 0;
        radio_policy_record(record);
        if(storage_fault) return 0;
        memcpy(data,record+offset,count); return 1;
    }
    case CONFIG_RECORD_METER: {
        unsigned char record[CONFIG_METER_RECORD_SIZE];
        if(index) return 0;
        meter_record(record);
        if(storage_fault) return 0;
        memcpy(data,record+offset,count); return 1;
    }
    case CONFIG_RECORD_SETTINGS: address=eeprom_table.settings; break;
    case CONFIG_RECORD_RX: address=eeprom_table.rx_antennas; break;
    case CONFIG_RECORD_RADIO: address=eeprom_table.radio_settings; break;
    case CONFIG_RECORD_PTT: address=eeprom_table.struct_ptt; break;
    case CONFIG_RECORD_ANTENNA:
        if(index>=BAND_MAX) return 0;
        address=eeprom_table.antenna[index]; break;
    case CONFIG_RECORD_BAND:
        if(index>=BAND_MAX) return 0;
        address=eeprom_table.band[index]; break;
    case CONFIG_RECORD_ARRAY: case CONFIG_RECORD_STACK:
        if(index>=4*BAND_MAX) return 0;
        /* Inactive submenu slots contain unspecified old bytes. Never export
         * one as if it were a valid active record of the requested type. */
        read_record(eeprom_table.antenna[index/4]+2u+index%4,&type,1);
        if(storage_fault || type!=(kind==CONFIG_RECORD_ARRAY ? 1 : 2)) return 0;
        address=submenu_address(index/4+1u,index%4); break;
    default: return 0;
    }
    read_record(address,header,2);
    if(kind==CONFIG_RECORD_BAND && header[0]==CONFIG_FIVE_SEGMENT_BAND_SIZE && !header[1]) {
        /* Synthesize the v12 form in the caller's chunk buffer, leaving the
         * old EEPROM record untouched. */
        read_record(address+offset,data,count);
        if(storage_fault || (offset<=4 && offset+count>4 && data[4-offset]>5)) return 0;
        if(!offset) data[0]=CONFIG_BAND_RECORD_SIZE;
        while(count && offset+count>CONFIG_FIVE_SEGMENT_BAND_SIZE) data[--count]=0;
        return 1;
    }
    if(storage_fault || ((unsigned int)header[0]|((unsigned int)header[1]<<8))!=size) return 0;
    read_record(address+offset,data,count);
    return !storage_fault;
}
