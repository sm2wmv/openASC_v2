#include "front_panel/eeprom_layout.h"
#include "front_panel/eeprom.h"
#include "front_panel/eeprom_m24.h"
#include "config_readback.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
static unsigned char memory[65536], unavailable, startup;
static unsigned reads,writes,last_read_start,last_read_length,fail_read,fail_write;
uint8_t eeprom_read_byte(const uint8_t *address) { assert((uintptr_t)address==1); return startup; }
void eeprom_update_byte(uint8_t *address,uint8_t value) { assert((uintptr_t)address==1); startup=value; }
unsigned char eeprom_m24_read_block(unsigned int start,unsigned int length,unsigned char *data)
{
    ++reads; assert((uint32_t)start+length<=sizeof memory);
    last_read_start=start; last_read_length=length;
    if(unavailable || reads==fail_read) return 1;
    memcpy(data,memory+start,length); return 0;
}
unsigned char eeprom_m24_update_block(unsigned int start,unsigned int length,const unsigned char *data)
{
    ++writes; assert((uint32_t)start+length<=sizeof memory);
    if(unavailable || writes==fail_write) return 1;
    memcpy(memory+start,data,length); return 0;
}
static void check_table_io(void)
{
    struct_eeprom_table expected={0};
    struct_runtime_settings runtime={0};
    unsigned int i,before,pages=(sizeof expected+63u)/64u;
    /* Independent fixture for the existing layout. */
    expected.struct_size=sizeof expected;
    for(i=0;i<BAND_MAX;++i) {
        expected.antenna[i]=256u+512u*i;
        expected.band[i]=6656u+128u*i;
        expected.antenna1_sub_menu[i]=8448u+1024u*i;
        expected.antenna2_sub_menu[i]=8704u+1024u*i;
        expected.antenna3_sub_menu[i]=8960u+1024u*i;
        expected.antenna4_sub_menu[i]=9216u+1024u*i;
    }
    expected.rx_antennas=5888; expected.settings=8064; expected.radio_settings=6400;
    expected.struct_ptt=6528; expected.runtime_settings=8320;
    memset(memory,0xff,sizeof expected+1);
    memset(memory+EEPROM_RUNTIME_BASE,0xff,sizeof runtime);
    eeprom_create_table();
    assert(eeprom_is_healthy() && writes==pages+2 && !memcmp(memory,&expected,sizeof expected));
    assert(memory[sizeof expected]==0xff);
    eeprom_get_runtime_settings(&runtime);
    assert(runtime.lcd_backlight_value==20 && runtime.radio_ptt_output==1 && runtime.amplifier_ptt_output==1);
    runtime.lcd_backlight_value=65; eeprom_save_runtime_settings(&runtime);
    before=reads; eeprom_read_table();
    assert(eeprom_is_healthy() && reads==before+pages);
    before=writes; eeprom_create_table();
    assert(eeprom_is_healthy() && writes==before+pages+1);
    assert(!memcmp(memory+EEPROM_RUNTIME_BASE,&runtime,sizeof runtime));

    /* Stop at the first page failure and keep settings writes blocked. */
    for(i=1;i<=pages;++i) {
        fail_read=reads+i; before=writes;
        eeprom_read_table(); assert(!eeprom_is_healthy() && reads==fail_read);
        eeprom_save_runtime_settings(&runtime); assert(writes==before);
        fail_read=0; eeprom_read_table(); assert(eeprom_is_healthy());
        fail_write=writes+i; eeprom_create_table();
        assert(!eeprom_is_healthy() && writes==fail_write);
        eeprom_save_runtime_settings(&runtime); assert(writes==fail_write);
        assert(!memcmp(memory+EEPROM_RUNTIME_BASE,&runtime,sizeof runtime));
        fail_write=0; eeprom_read_table(); assert(eeprom_is_healthy());
    }
}

int main(void)
{
    struct_eeprom_table table,broken;
    struct_runtime_settings runtime,empty;
    unsigned i,j,before;
    memset(&runtime,0,sizeof runtime); runtime.lcd_backlight_value=65;
    memset(&empty,0,sizeof empty);
    check_table_io();
    memcpy(&table,memory,sizeof table);
    {
        struct_band band={0};
        struct_band_segment blank={0};
        unsigned char part[CONFIG_READ_CHUNK],*slot=memory+table.band[BAND_MAX-1];
        unsigned offset;
        assert(config_read_size_version(CONFIG_RECORD_BAND,5)==44);
        for(i=6;i<=11;++i) assert(config_read_size_version(CONFIG_RECORD_BAND,i)==105);
        assert(config_read_size(CONFIG_RECORD_BAND)==125);
        /* Retain every byte of the old payload in readback, including the
         * last S5 output. Unused slot bytes may contain a previous setup. */
        band.struct_size=105; band.segment_count=5; band.band_lock_conf=0x155;
        band.segments[4].low=50000; band.segments[4].high=50500;
        memset(slot,0xff,128); memcpy(slot,&band,105); slot[104]=17;
        before=writes;
        eeprom_get_band_data(BAND_MAX,&band);
        assert(eeprom_is_healthy() && band.struct_size==sizeof band && band.segment_count==5);
        assert(band.band_lock_conf==0x155 && band.segments[4].high==50500);
        assert(!memcmp(&band.segments[5],&blank,sizeof blank));
        for(offset=0;offset<125;++offset) {
            unsigned n=125-offset>sizeof part ? sizeof part : 125-offset;
            assert(eeprom_read_config_chunk(CONFIG_RECORD_BAND,BAND_MAX-1,offset,n,part));
            for(i=0;i<n;++i) {
                unsigned pos=offset+i;
                assert(part[i]==(!pos ? 125 : pos<105 ? slot[pos] : 0));
            }
        }
        assert(writes==before && slot[0]==105 && slot[105]==255);
        slot[4]=6;
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_BAND,BAND_MAX-1,4,1,part));
        eeprom_get_band_data(BAND_MAX,&band);
        assert(!eeprom_is_healthy() && !band.segment_count);
        eeprom_read_table(); assert(eeprom_is_healthy());
        /* The host ABI may pad before segments. Runtime round-trip here,
         * packed AVR readback for all records is checked separately below. */
        band.struct_size=sizeof band; band.segment_count=6;
        band.segments[5].low=50500; band.segments[5].high=50600;
        band.segments[5].length=15; band.segments[5].outputs[14]=25;
        slot[128]=0xaa;
        eeprom_save_band_data(BAND_MAX,&band);
        memset(&band,0,sizeof band); eeprom_get_band_data(BAND_MAX,&band);
        assert(eeprom_is_healthy() && band.segment_count==6 && band.segments[5].low==50500);
        assert(band.segments[5].length==15 && band.segments[5].outputs[14]==25 && slot[128]==0xaa);
    }
    {
        unsigned char masks[BAND_MAX],record[CONFIG_SEGMENT_TUNE_RECORD_SIZE];
        for(i=0;i<BAND_MAX;++i) masks[i]=i%2 ? 63 : 32;
        assert(!eeprom_get_segment_tune(1)); eeprom_save_segment_tune(masks);
        for(i=1;i<=BAND_MAX;++i) assert(eeprom_get_segment_tune(i)==masks[i-1]);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_SEGMENT_TUNE,0,0,sizeof record,record));
        assert(config_segment_tune_valid(record) && !memcmp(record+3,masks,BAND_MAX));
        masks[0]=64; config_segment_tune_encode(record,masks);
        assert(!config_segment_tune_valid(record));
        memory[SEGMENT_TUNE_ADDRESS+3]^=1; assert(!eeprom_get_segment_tune(1) && !eeprom_is_healthy());
        eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy() && !eeprom_get_segment_tune(1));
        memset(memory+SEGMENT_TUNE_ADDRESS,255,sizeof record);
        assert(!eeprom_get_segment_tune(1) && eeprom_is_healthy()); /* Absent extension on previous firmware. */
    }
    eeprom_save_runtime_settings(&runtime); memset(&runtime,0,sizeof runtime);
    eeprom_get_runtime_settings(&runtime); assert(runtime.lcd_backlight_value==65);
    {
        unsigned char record[CONFIG_CAT_OPTIONS_RECORD_SIZE],part[CONFIG_CAT_OPTIONS_RECORD_SIZE];
        memset(memory+CAT_OPTIONS_ADDRESS,255,sizeof record);
        before=writes; assert(!eeprom_get_rx_preamp() && !eeprom_get_cat_usb() && writes==before);
        memory[CAT_OPTIONS_ADDRESS-1]=0x6a; memory[CAT_OPTIONS_ADDRESS+sizeof record]=0xa6;
        eeprom_save_cat_options(3,1); assert(eeprom_get_rx_preamp()==3 && eeprom_get_cat_usb()==1);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_CAT_OPTIONS,0,0,sizeof record,record));
        assert(config_cat_options_valid(record) && record[3]==7);
        before=writes;
        for(i=0;i<sizeof record;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_CAT_OPTIONS,0,i,1,part) && part[0]==record[i]);
            memory[CAT_OPTIONS_ADDRESS+i]^=1;
            assert(!eeprom_get_rx_preamp() && !eeprom_get_cat_usb());
            memory[CAT_OPTIONS_ADDRESS+i]^=1;
        }
        assert(writes==before && memory[CAT_OPTIONS_ADDRESS-1]==0x6a && memory[CAT_OPTIONS_ADDRESS+sizeof record]==0xa6);
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_CAT_OPTIONS,1,0,1,part));
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_CAT_OPTIONS,0,sizeof record-1,2,part));
        eeprom_save_cat_options(0,0); assert(!eeprom_get_rx_preamp() && !eeprom_get_cat_usb());
        for(i=0;i<2;++i) {
            eeprom_save_cat_options(0,(unsigned char)i);
            for(j=0;j<=CONFIG_RX_PREAMP_MAX;++j) {
                eeprom_set_rx_preamp((unsigned char)j);
                assert(eeprom_get_rx_preamp()==j && eeprom_get_cat_usb()==i);
                assert(eeprom_read_config_chunk(CONFIG_RECORD_CAT_OPTIONS,0,0,sizeof record,record));
                assert(config_cat_options_valid(record) && record[3]==(j|(i<<2)));
            }
            before=writes; eeprom_set_rx_preamp(4); eeprom_set_rx_preamp(255);
            assert(writes==before && eeprom_get_rx_preamp()==3 && eeprom_get_cat_usb()==i);
        }
        assert(memory[CAT_OPTIONS_ADDRESS-1]==0x6a && memory[CAT_OPTIONS_ADDRESS+sizeof record]==0xa6);
    }
    {
        unsigned char record[6],part[6];
        const unsigned int extension=TXRX_POLICY_ADDRESS;
        before=writes;
        assert(eeprom_get_txrx_enabled()==1);
        memset(memory+extension,255,6); assert(eeprom_get_txrx_enabled()==1 && writes==before);
        memory[extension-1]=0x8c; memory[extension+6]=0xc8;
        eeprom_save_txrx_enabled(0); assert(eeprom_get_txrx_enabled()==0);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,0,6,record));
        assert(config_txrx_policy_valid(record) && record[3]==0);
        for(i=0;i<6;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,i,1,part) && part[0]==record[i]);
            memory[extension+i]^=1; assert(eeprom_get_txrx_enabled()==1); memory[extension+i]^=1;
        }
        assert(memory[extension-1]==0x8c && memory[extension+6]==0xc8);
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,1,0,1,part));
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,5,2,part));
        config_txrx_policy_encode(record,2); assert(!config_txrx_policy_valid(record));
        memcpy(memory+extension,record,6); assert(eeprom_get_txrx_enabled()==1);
        eeprom_save_txrx_enabled(1); assert(eeprom_get_txrx_enabled()==1);
        assert(!eeprom_get_sk3w_buttons()); /* Existing version-1 records. */
        eeprom_save_button_policy(1,1,0); assert(eeprom_get_txrx_enabled() && eeprom_get_sk3w_buttons());
        assert(eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,0,6,record));
        assert(config_txrx_policy_valid(record) && record[2]==2 && record[3]==3);
        assert(!eeprom_get_allow_band_followers()); /* A v2 record defaults off. */
        eeprom_save_button_policy(0,1,1);
        assert(eeprom_get_allow_band_followers() && !eeprom_get_txrx_enabled() && eeprom_get_sk3w_buttons());
        assert(eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,0,6,record));
        assert(config_txrx_policy_valid(record) && record[2]==3 && record[3]==6);
        memory[extension+4]^=1; assert(!eeprom_get_allow_band_followers());
        eeprom_save_button_policy(0,1,0); assert(!eeprom_get_txrx_enabled() && eeprom_get_sk3w_buttons());
        eeprom_save_button_policy(1,0,0); assert(eeprom_get_txrx_enabled() && !eeprom_get_sk3w_buttons());
        memset(memory+extension,255,6); assert(eeprom_get_txrx_enabled() && !eeprom_get_sk3w_buttons());
        unavailable=1; assert(!eeprom_read_config_chunk(CONFIG_RECORD_TXRX_POLICY,0,0,6,part));
        assert(!eeprom_is_healthy()); unavailable=0; eeprom_read_table();
    }
    {
        unsigned char record[6],part[6];
        const unsigned int extension=RADIO_POLICY_ADDRESS;
        before=writes;
        assert(eeprom_get_radio_poll_policy()==1); /* Absent extension preserves the old TX behaviour. */
        memset(memory+extension,255,6); assert(eeprom_get_radio_poll_policy()==1 && writes==before);
        memory[extension-1]=0x8c; memory[extension+6]=0xc8;
        eeprom_save_radio_poll_policy(0); assert(eeprom_get_radio_poll_policy()==0);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_RADIO_POLICY,0,0,6,record));
        assert(config_radio_policy_valid(record) && record[3]==0);
        for(i=0;i<6;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_RADIO_POLICY,0,i,1,part) && part[0]==record[i]);
            memory[extension+i]^=1; assert(eeprom_get_radio_poll_policy()==1); memory[extension+i]^=1;
        }
        assert(memory[extension-1]==0x8c && memory[extension+6]==0xc8);
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_RADIO_POLICY,1,0,1,part));
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_RADIO_POLICY,0,5,2,part));
        config_radio_policy_encode(record,2); assert(!config_radio_policy_valid(record));
        memcpy(memory+extension,record,6); assert(eeprom_get_radio_poll_policy()==1);
        eeprom_save_radio_poll_policy(1); assert(eeprom_get_radio_poll_policy()==1);
        unavailable=1; assert(!eeprom_read_config_chunk(CONFIG_RECORD_RADIO_POLICY,0,0,6,part));
        assert(!eeprom_is_healthy()); unavailable=0; eeprom_read_table();
    }
    {
        unsigned char text,marker,samples,record[8],part[8];
        uint16_t crc;
        const unsigned int extension=METER_SETTINGS_ADDRESS;
        eeprom_get_meter_settings(&text,&marker,&samples);
        assert(text==10 && marker==10 && samples==1); /* Old/erased EEPROM: one second, live bars. */
        memory[extension-1]=0xa5; memory[extension+8]=0x5a;
        eeprom_save_meter_settings(5,10,4); eeprom_get_meter_settings(&text,&marker,&samples);
        assert(text==5 && marker==10 && samples==4 && memory[extension-1]==0xa5 && memory[extension+8]==0x5a);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_METER,0,0,8,record));
        assert(config_meter_valid(record) && record[2]==2 && record[3]==5 && record[4]==10 && record[5]==4);
        for(i=0;i<8;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_METER,0,i,1,part)); assert(part[0]==record[i]);
            memory[extension+i]^=1; eeprom_get_meter_settings(&text,&marker,&samples);
            assert(text==10 && marker==10 && samples==1); memory[extension+i]^=1;
        }
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER,1,0,1,part));
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER,0,7,2,part));
        eeprom_save_meter_settings(0,255,16); eeprom_get_meter_settings(&text,&marker,&samples);
        assert(!text && marker==255 && samples==16);
        /* Prior peak-hold EEPROM format is accepted, without a write on read. */
        record[2]=1; record[5]=0; crc=config_read_crc(record,6); record[6]=crc>>8; record[7]=crc&255;
        memcpy(memory+extension,record,8); before=writes;
        eeprom_get_meter_settings(&text,&marker,&samples);
        assert(text==5 && marker==10 && samples==1 && writes==before);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_METER,0,0,8,part) && !memcmp(record,part,8));
        for(i=0;i<4;++i) {
            record[2]=i==0 ? 1 : i==3 ? 3 : 2; record[5]=i==1 ? 0 : i==2 ? 17 : 1;
            crc=config_read_crc(record,6); record[6]=crc>>8; record[7]=crc&255;
            assert(!config_meter_valid(record)); memcpy(memory+extension,record,8);
            eeprom_get_meter_settings(&text,&marker,&samples);
            assert(text==10 && marker==10 && samples==1 && writes==before);
        }
        assert(memory[extension-1]==0xa5 && memory[extension+8]==0x5a);
        unavailable=1; assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER,0,0,8,record));
        assert(!eeprom_is_healthy()); unavailable=0; eeprom_read_table();
    }
    {
        struct_band band={0};
        /* Separate scales record fits between legacy radio data and policy. */
        const uint16_t scales[BAND_MAX]={0,3000,10000,1,65535,0,5000,1500,2000};
        unsigned char record[CONFIG_METER_SCALE_RECORD_SIZE],part[CONFIG_METER_SCALE_RECORD_SIZE];
        const unsigned int extension=METER_SCALES_ADDRESS;
        before=writes;
        for(i=0;i<=10;++i) assert(!eeprom_get_meter_scale(i));
        assert(writes==before);
        memory[extension-1]=0x6a; memory[extension+CONFIG_METER_SCALE_RECORD_SIZE]=0xa6;
        eeprom_save_meter_scales(scales);
        for(i=0;i<BAND_MAX;++i) assert(eeprom_get_meter_scale(i+1u)==scales[i]);
        assert(!eeprom_get_meter_scale(0) && !eeprom_get_meter_scale(BAND_MAX+1));
        assert(eeprom_read_config_chunk(CONFIG_RECORD_METER_SCALES,0,0,sizeof record,record));
        assert(config_meter_scales_valid(record) && record[5]==0xb8 && record[6]==0x0b);
        before=writes;
        for(i=0;i<sizeof record;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_METER_SCALES,0,i,1,part) && part[0]==record[i]);
            memory[extension+i]^=1; assert(!eeprom_get_meter_scale(2)); memory[extension+i]^=1;
        }
        assert(writes==before && memory[extension-1]==0x6a && memory[extension+sizeof record]==0xa6);
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER_SCALES,1,0,1,part));
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER_SCALES,0,sizeof record-1,2,part));
        unavailable=1; assert(!eeprom_read_config_chunk(CONFIG_RECORD_METER_SCALES,0,0,23,part));
        assert(!eeprom_is_healthy()); unavailable=0; eeprom_read_table();
        band.band_lock_conf=0x155; eeprom_save_band_data(3,&band);
        before=reads; assert(eeprom_get_band_lock_conf(3)==0x155 && reads==before+1);
        assert(last_read_start==table.band[2]+offsetof(struct_band,band_lock_conf));
        assert(last_read_length==sizeof band.band_lock_conf);
        for(i=0;i<100;++i) assert(eeprom_get_band_lock_conf(3)==0x155);
        assert(reads==before+1); /* Rejected/repeated band requests do not keep reading EEPROM. */
        assert(!eeprom_get_band_lock_conf(0) && !eeprom_get_band_lock_conf(BAND_MAX+1) && reads==before+1);
        band.band_lock_conf=0x80; eeprom_save_band_data(3,&band);
        assert(eeprom_get_band_lock_conf(3)==0x80 && reads==before+2);
        band.band_lock_conf=0x40; eeprom_save_band_data(4,&band);
        assert(eeprom_get_band_lock_conf(4)==0x40 && reads==before+3);
        assert(eeprom_get_band_lock_conf(3)==0x80 && reads==before+4);
        eeprom_read_table(); before=reads;
        assert(eeprom_get_band_lock_conf(3)==0x80 && reads==before+1);
        unavailable=1; assert(!eeprom_get_band_lock_conf(4) && !eeprom_is_healthy());
        before=reads; assert(!eeprom_get_band_lock_conf(3) && reads==before);
        unavailable=0; eeprom_read_table(); assert(eeprom_is_healthy());
    }
    /* Validate every byte, except the reserved RX submenu slots which may
     * contain arbitrary data from older installations. Never repair on read. */
    for(i=0;i<sizeof table;++i) {
        unsigned unused=i>=offsetof(struct_eeprom_table,rx_antenna_sub_menu) &&
                        i<offsetof(struct_eeprom_table,runtime_settings);
        before=writes; memory[i]^=0xff; eeprom_read_table();
        assert(eeprom_is_healthy()==unused && writes==before);
        memory[i]^=0xff;
        if(unused) continue;
        eeprom_save_runtime_settings(&runtime); assert(writes==before);
        before=reads; eeprom_get_runtime_settings(&runtime);
        assert(reads==before && !memcmp(&runtime,&empty,sizeof runtime));
    }
    broken=table; broken.settings=table.runtime_settings;
    memcpy(memory,&broken,sizeof broken); eeprom_read_table(); assert(!eeprom_is_healthy());
    eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy());
    eeprom_get_runtime_settings(&runtime);
    assert(runtime.lcd_backlight_value==20 && runtime.radio_ptt_output==1 && runtime.amplifier_ptt_output==1);
    {
        unsigned char data[32],copy[32];
        unsigned kind,index,offset,size,address;
        unsigned old_writes=writes;
        for(kind=1;kind<=8;++kind) {
            size=config_read_size(kind);
            for(index=0;index<(kind<=4 ? 1u : kind<=6 ? BAND_MAX : 4*BAND_MAX);++index) {
                address=kind==1 ? table.settings : kind==2 ? table.rx_antennas : kind==3 ? table.radio_settings : kind==4 ? table.struct_ptt :
                    kind==5 ? table.antenna[index] : kind==6 ? table.band[index] : EEPROM_SUBMENU_BASE+1024u*(index/4)+256u*(index%4);
                for(offset=0;offset<size;++offset) memory[address+offset]=(unsigned char)(offset+index);
                memory[address]=(unsigned char)size; memory[address+1]=(unsigned char)(size>>8);
                if(kind>=7) memory[table.antenna[index/4]+2+index%4]=(kind==7 ? 1 : 2);
                for(offset=0;offset<size;offset+=32) {
                    unsigned char n=(unsigned char)(size-offset>32 ? 32 : size-offset);
                    memcpy(copy,memory+address+offset,n);
                    assert(eeprom_read_config_chunk(kind,index,offset,n,data));
                    assert(!memcmp(copy,data,n));
                }
                assert(!eeprom_read_config_chunk(kind,index,size,1,data));
                assert(!eeprom_read_config_chunk(kind,index,size-1,2,data));
                assert(!eeprom_read_config_chunk(kind,index,0,33,data));
                assert(!eeprom_read_config_chunk(kind,index,65535,1,data));
                memory[address]=0; assert(!eeprom_read_config_chunk(kind,index,0,1,data));
            }
        }
        assert(!eeprom_read_config_chunk(0,0,0,1,data));
        assert(!eeprom_read_config_chunk(1,1,0,1,data));
        assert(!eeprom_read_config_chunk(5,BAND_MAX,0,1,data));
        assert(!eeprom_read_config_chunk(7,4*BAND_MAX,0,1,data));
        assert(!eeprom_read_config_chunk(8,0,0,0,data));
        assert(writes==old_writes);
    }
    {
        uint8_t enabled,f,s,watts[BAND_MAX],record[CONFIG_RADIO_FEATURES_RECORD_SIZE],part[CONFIG_RADIO_FEATURES_RECORD_SIZE];
        memset(memory+RADIO_FEATURES_ADDRESS,255,sizeof record); before=writes;
        eeprom_get_radio_features(&enabled,&f,&s); assert(!enabled && !f && s==3 && writes==before);
        memory[RADIO_FEATURES_ADDRESS-1]=0x4a; memory[RADIO_FEATURES_ADDRESS+sizeof record]=0xa4;
        for(i=0;i<BAND_MAX;++i) watts[i]=10+i;
        eeprom_save_radio_features(1,4,5,watts); eeprom_get_radio_features(&enabled,&f,&s); assert(enabled && f==4 && s==5);
        for(i=0;i<BAND_MAX;++i) assert(eeprom_get_band_power(i+1u)==watts[i]);
        eeprom_set_band_power(BAND_6M,50); eeprom_set_radio_power_enabled(0);
        assert(eeprom_get_band_power(BAND_6M)==50 && eeprom_get_band_power(1)==10);
        eeprom_get_radio_features(&enabled,&f,&s); assert(!enabled && f==4 && s==5);
        assert(eeprom_read_config_chunk(CONFIG_RECORD_RADIO_FEATURES,0,0,sizeof record,record));
        assert(config_radio_features_valid(record));
        for(i=0;i<sizeof record;++i) {
            assert(eeprom_read_config_chunk(CONFIG_RECORD_RADIO_FEATURES,0,i,1,part) && part[0]==record[i]);
            memcpy(part,record,sizeof record); part[i]^=1; assert(!config_radio_features_valid(part));
        }
        assert(!eeprom_read_config_chunk(CONFIG_RECORD_RADIO_FEATURES,1,0,1,part));
        assert(memory[RADIO_FEATURES_ADDRESS-1]==0x4a && memory[RADIO_FEATURES_ADDRESS+sizeof record]==0xa4);
        for(i=0;i<sizeof record;++i) {
            memory[RADIO_FEATURES_ADDRESS+i]^=1; eeprom_get_radio_features(&enabled,&f,&s);
            assert(!eeprom_is_healthy()); /* Includes a damaged size/version header. */
            memcpy(memory+RADIO_FEATURES_ADDRESS,record,sizeof record); eeprom_create_table(); eeprom_read_table();
            assert(eeprom_is_healthy());
        }
    }
    unavailable=1; eeprom_save_runtime_settings(&runtime); assert(!eeprom_is_healthy());
    unavailable=0; before=writes; eeprom_save_runtime_settings(&runtime); assert(writes==before);
    eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy());
    eeprom_write_startup_byte(6); assert(eeprom_read_startup_byte()==6);
    puts("EEPROM records: legacy table, damaged pointers, write suppression and explicit recovery passed");
    return 0;
}
