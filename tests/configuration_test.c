#include "front_panel/configuration.h"
#include "front_panel/route_codec.h"
#include "front_panel/eeprom.h"
#include "config_readback.h"
static unsigned char segment_tune_masks[BAND_MAX];
void eeprom_save_segment_tune(const unsigned char *masks)
{ unsigned i; for(i=0;i<BAND_MAX;++i) segment_tune_masks[i]=masks ? masks[i] : 0; }
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
static struct {
    struct_antenna ant;
    struct_rx_antennas rx;
    struct_band band;
    struct_radio_settings radio;
    struct_setting settings;
    struct_ptt ptt;
    union { struct_sub_menu_array a; struct_sub_menu_stack s; } sub[4];
} live;
static unsigned saves, healthy=1, routes, creates;
static uint8_t fail_create,fail_read;
static uint8_t startup_byte;
void eeprom_write_startup_byte(unsigned char value) { startup_byte=value; }
static struct_antenna saved_ant;
static unsigned char text_hold,marker_hold,bar_samples;
static unsigned char no_poll_tx;
static unsigned char rx_preamp,cat_usb;
void eeprom_save_cat_options(unsigned char value,unsigned char usb) { rx_preamp=value; cat_usb=usb; ++saves; }
static unsigned char txrx_enabled;
static unsigned char sk3w_buttons, allow_followers;
void eeprom_save_button_policy(unsigned char txrx,unsigned char sk3w,unsigned char followers) { txrx_enabled=txrx; sk3w_buttons=sk3w; allow_followers=followers; ++saves; }
void eeprom_save_txrx_enabled(unsigned char value) { txrx_enabled=value; ++saves; }
static uint16_t meter_scales[BAND_MAX];
void eeprom_save_meter_scales(const uint16_t *values) { memcpy(meter_scales,values,sizeof meter_scales); ++saves; }
void eeprom_save_radio_poll_policy(unsigned char value) { no_poll_tx=value; ++saves; }
void eeprom_save_meter_settings(unsigned char text,unsigned char marker,unsigned char samples)
{ text_hold=text; marker_hold=marker; bar_samples=samples; ++saves; }
struct_antenna *antenna_ctrl_get_antenna_ptr(void) { return &live.ant; }
struct_rx_antennas *antenna_ctrl_get_rx_antenna_ptr(void) { return &live.rx; }
struct_band *band_ctrl_get_band_ptr(void) { return &live.band; }
struct_radio_settings *radio_settings_get_ptr(void) { return &live.radio; }
struct_setting *main_get_settings_ptr(void) { return &live.settings; }
struct_ptt *sequencer_get_ptt_ptr(void) { return &live.ptt; }
struct_sub_menu_array *sub_menu_get_array_ptr(unsigned char i) { assert(i<4); return &live.sub[i].a; }
struct_sub_menu_stack *sub_menu_get_stack_ptr(unsigned char i) { assert(i<4); return &live.sub[i].s; }
void eeprom_save_ant_structure(unsigned char band,struct_antenna *p)
{ assert(band>=1 && band<=BAND_MAX && p->struct_size==sizeof *p); saved_ant=*p; ++saves; }
void eeprom_save_ant_sub_menu_array_structure(unsigned char band,unsigned char i,struct_sub_menu_array *p)
{ assert(band>=1 && band<=BAND_MAX && i<4 && p->struct_size==sizeof *p); ++saves; }
void eeprom_save_ant_sub_menu_stack_structure(unsigned char band,unsigned char i,struct_sub_menu_stack *p)
{ assert(band>=1 && band<=BAND_MAX && i<4 && p->struct_size==sizeof *p); ++saves; }
void eeprom_save_band_data(unsigned char band,struct_band *p)
{ assert(band>=1 && band<=BAND_MAX && p->struct_size==sizeof *p); ++saves; }
#define SAVE_FN(name,type) void name(type *p) { assert(p->struct_size==sizeof *p); ++saves; }
SAVE_FN(eeprom_save_rx_ant_structure,struct_rx_antennas)
SAVE_FN(eeprom_save_settings_structure,struct_setting)
SAVE_FN(eeprom_save_radio_settings_structure,struct_radio_settings)
SAVE_FN(eeprom_save_ptt_data,struct_ptt)
unsigned char eeprom_is_healthy(void) { return (unsigned char)healthy; }
void eeprom_create_table(void) { ++creates; healthy=!fail_create; }
void eeprom_read_table(void) { ++creates; healthy=!fail_read; }
static void reject(uint8_t command,uint8_t length,const uint8_t *p)
{
    unsigned char before[sizeof live]; unsigned previous=saves;
    memcpy(before,&live,sizeof live);
    assert(!configuration_apply(command,length,p));
    assert(!memcmp(before,&live,sizeof live) && saves==previous);
}
static void accept(uint8_t cmd,const uint8_t *p,uint8_t n) { assert(configuration_apply(cmd,n,p)); }
#define ACCEPT(cmd,...) do { const uint8_t d[]={__VA_ARGS__}; accept(cmd,d,sizeof d); } while(0)
static void route(uint8_t address,uint8_t n,const uint8_t *outputs,void *context)
{ assert(context==&routes && n && n<=15 && outputs[0]); assert(address==0 || address==25); ++routes; }
static void check_configurator_file(const char *path)
{
    FILE *file=fopen(path,"rb");
    unsigned commands=0,done=0;
    int byte;
    assert(file);
    while((byte=fgetc(file))!=EOF) {
        uint8_t data[50]; int command,length;
        assert(byte==0xfe && fgetc(file)==0xfe);
        command=fgetc(file); length=fgetc(file);
        assert(command>=0 && length>=0 && length<=50);
        assert(fread(data,1,(size_t)length,file)==(size_t)length && fgetc(file)==0xfd);
        if(command==4) { assert(!length); ++done; }
        else if(command==CONFIG_READ_INFO) { assert(!commands && !length); } /* Dispatch tested separately. */
        else if(!configuration_apply((uint8_t)command,(uint8_t)length,data)) {
            fprintf(stderr,"Rejected Configurator command %u: 0x%02x length %d subcommand %u in %s\n",commands,command,length,length ? data[0] : 0,path);
            assert(0);
        }
        ++commands;
    }
    assert(!ferror(file) && done==1 && commands>300);
    assert(startup_byte==6);
    fclose(file);
    printf("Configurator/firmware interoperability: %u commands accepted from %s\n",commands,path);
}

static uint8_t radio_features[CONFIG_RADIO_FEATURES_RECORD_SIZE];
void eeprom_save_radio_features(unsigned char enabled,unsigned char f,unsigned char s,const unsigned char *watts) {
    config_radio_features_encode(radio_features,enabled,f,s,watts); ++saves;
}

int main(int argc,char **argv)
{
    uint8_t d[60]={0},saved[26],n;
    unsigned i;
    if(argc>1) {
        for(i=1;i<(unsigned)argc;++i) check_configurator_file(argv[i]);
        return 0;
    }
    configuration_reset();
    ACCEPT(0x14,3,1); assert(no_poll_tx==1);
    ACCEPT(0x14,3,0); assert(no_poll_tx==0);
    reject(0x14,1,(uint8_t[]){3}); reject(0x14,2,(uint8_t[]){3,2}); reject(0x14,3,(uint8_t[]){3,0,1});
    healthy=0; assert(!configuration_apply(0x14,2,(uint8_t[]){3,1})); healthy=1;
    ACCEPT(0x15,6,5,10); assert(text_hold==5 && marker_hold==10 && bar_samples==1);
    reject(0x15,2,(uint8_t[]){6,5}); reject(0x15,4,(uint8_t[]){6,5,10,0});
    ACCEPT(0x15,6,0,255); assert(!text_hold && marker_hold==255 && bar_samples==1);
    for(i=1;i<=16;++i) {
        ACCEPT(0x15,6,7,9,(uint8_t)i); assert(text_hold==7 && marker_hold==9 && bar_samples==i);
    }
    reject(0x15,4,(uint8_t[]){6,5,10,17}); reject(0x15,4,(uint8_t[]){6,5,10,255});
    reject(0x15,5,(uint8_t[]){6,5,10,1,0});
    assert(text_hold==7 && marker_hold==9 && bar_samples==16);
    ACCEPT(0x15,6,5,10); assert(text_hold==5 && marker_hold==10 && bar_samples==1);
    healthy=0; assert(!configuration_apply(0x15,3,(uint8_t[]){6,5,10})); healthy=1;
    healthy=0; assert(!configuration_apply(0x15,4,(uint8_t[]){6,5,10,4})); healthy=1;
    ACCEPT(0x15,1,25,0,0); assert(live.settings.network_address==25); /* Slave count unused. */
    ACCEPT(0x15,1,1,26,1); reject(0x15,4,(uint8_t[]){1,2,2,1});
    ACCEPT(0x14,2,1,2,1,8,0,0x94,100,0,0x99); /* Old uninitialized tenth byte. */
    assert(live.radio.civ_addr==0x94 && live.radio.stopbits==0 && live.radio.cat_enabled==1);
    ACCEPT(0x14,2,0,1,1,8,2,0,50,0); ACCEPT(0x14,1);
    reject(0x14,9,(uint8_t[]){2,0,1,1,8,3,0,50,0});
    for(i=RADIO_MODEL_FTDX101;i<=RADIO_MODEL_MAX;++i) {
        ACCEPT(0x14,2,(uint8_t)i,1,1,8,2,0,50,0);
        assert(live.radio.radio_model==i);
    }
    reject(0x14,9,(uint8_t[]){2,RADIO_MODEL_MAX+1,1,1,8,2,0,50,0});
    ACCEPT(0x13,1,0,11,13,'T','w','e','l','f','t','h',' ','r','x',' ','a','n');
    assert(live.rx.name_length[11]==13 && live.rx.output_length[0]==0);
    ACCEPT(0x13,2,11,4,1,12,255,0); ACCEPT(0x13,3,3,3,32,255,25);
    ACCEPT(0x13,3,4,3,6,255,25);
    assert(live.rx.band_output_length[4]==3 && live.rx.band_output_str[4][0]==6);
    reject(0x13,6,(uint8_t[]){3,5,3,1,255,25});
    ACCEPT(0x13,7,0); ACCEPT(0x13,7);
    ACCEPT(0x11,2,8,3,10,'1','2','3','4','5','6','7','8','9','0');
    assert(live.ant.antenna_text_length[3]==10 && !live.ant.antenna_flag[0]);
    ACCEPT(0x11,3,0,0,0,0);
    saved[0]=7; saved[1]=8; for(i=2;i<26;++i) saved[i]=(uint8_t)i;
    reject(0x11,3,saved); accept(0x11,saved,26);
    for(i=0;i<4;++i) accept(0x11,saved,3);
    reject(0x11,3,saved); assert(live.ant.rotator_max_rotation[3]==0x1617);
    accept(0x11,saved,26); ACCEPT(0x11,8,8,0); reject(0x11,3,saved); /* Context ended. */
    ACCEPT(0x11,3,SUBMENU_VERT_ARRAY,SUBMENU_STACK,0,0);
    ACCEPT(0x11,9,0,8); ACCEPT(0x11,9,1,6);
    ACCEPT(0x11,10,0,7,4,'N','N','E',' '); assert(live.sub[0].a.output_str_dir_length[0]==0);
    ACCEPT(0x11,11,0,7,3,1,255,25);
    ACCEPT(0x11,10,1,5,10,'1','2','3','4','5','6','7','8','9','0');
    ACCEPT(0x11,11,1,5,4,1,2,255,0);
    ACCEPT(0x11,6,14,6,12,255,0,254,255,25);
    ACCEPT(0x11,4,8,0x80,1,2,3); ACCEPT(0x11,5,0xff,0xff);
    for(i=0;i<26;++i) { configuration_reset(); reject(0x11,(uint8_t)i,saved); }
    for(i=4;i<256;++i) reject(0x11,4,(uint8_t[]){10,(uint8_t)i,0,0});
    reject(0x11,3,(uint8_t[]){9,0,9}); reject(0x11,3,(uint8_t[]){9,1,7});
    reject(0x11,4,(uint8_t[]){10,0,8,0}); reject(0x11,4,(uint8_t[]){10,1,6,0});
    reject(0x11,6,(uint8_t[]){6,0,3,13,255,0}); /* Local relay out of range. */
    reject(0x11,6,(uint8_t[]){6,0,3,1,2,255}); /* Missing destination. */
    reject(0x11,4,(uint8_t[]){6,0,1,255});
    ACCEPT(0x11,1,8); assert(saved_ant.antenna_comb_allowed==65535 && !live.ant.antenna_comb_allowed);
    ACCEPT(0x16,1,8,0x6d,0x60,0x70,0,0x70,0,0x74,4);
    assert(live.band.segments[0].low==28000 && live.band.segments[1].high==29700);
    ACCEPT(0x16,2,8,3,1,255,0); ACCEPT(0x16,3,8,3,2,255,25);
    ACCEPT(0x16,4,8,1,255); ACCEPT(0x16,7,8);
    d[0]=2; for(i=1;i<50;++i) d[i]=(uint8_t)i;
    accept(0x15,d,50); assert(live.settings.powermeter_vswr_limit[8]==0x1a1b && live.settings.powermeter_ref_power_limit[8]==0x2c2d);
    assert(live.settings.powermeter_update_rate_bargraph==0x3031);
    d[0]=8; memset(d+1,0,2*BAND_MAX); d[3]=0x0b; d[4]=0xb8; d[13]=0x27; d[14]=0x10; d[17]=d[18]=255;
    accept(0x15,d,1+2*BAND_MAX); assert(!meter_scales[0] && meter_scales[1]==3000 && meter_scales[6]==10000 && meter_scales[8]==65535);
    for(i=0;i<50;++i) if(i!=1+2*BAND_MAX) reject(0x15,(uint8_t)i,d);
    d[0]=6; for(i=0;i<BAND_MAX;++i) d[1+i]=21;
    accept(0x14,d,1+BAND_MAX); assert(segment_tune_masks[0]==21 && segment_tune_masks[BAND_MAX-1]==21);
    reject(0x14,BAND_MAX,d); d[BAND_MAX]=32; reject(0x14,1+BAND_MAX,d);
    assert(segment_tune_masks[BAND_MAX-1]==21);
    ACCEPT(0x15,9,0); assert(!txrx_enabled);
    ACCEPT(0x15,9,1); assert(txrx_enabled);
    for(i=2;i<256;++i) reject(0x15,2,(uint8_t[]){9,(uint8_t)i});
    reject(0x15,1,(uint8_t[]){9}); reject(0x15,3,(uint8_t[]){9,0,2});
    ACCEPT(0x15,9,1,1); assert(txrx_enabled && sk3w_buttons);
    ACCEPT(0x15,9,0,1,1); assert(!txrx_enabled && sk3w_buttons && allow_followers);
    reject(0x15,4,(uint8_t[]){9,0,1,2}); assert(allow_followers);
    ACCEPT(0x15,9,0,0); assert(!txrx_enabled && !sk3w_buttons && !allow_followers);
    ACCEPT(0x15,3,0,1,25,4,0x34,0x12,3,0); assert(live.settings.amp_func_conf==0x1234);
    for(i=8;i<256;++i) reject(0x15,9,(uint8_t[]){3,(uint8_t)i,1,25,4,0x34,0x12,3,0});
    d[0]=4; accept(0x15,d,25); assert(live.settings.aux_led_func==24);
    ACCEPT(0x15,5,192,168,0,10,255,255,255,0,192,168,0,1,0x13,0x88,1); ACCEPT(0x15,7);
    assert(live.settings.ethernet_port==5000 && runtime_settings.ethernet_local_mode==0);
    ACCEPT(0x18,2,1,2,3,4,5,6,7,7,1);
    ACCEPT(0x18,3,8,9,10,11,12,13,14,3,8);
    ACCEPT(0x18,4,15,16,17,18,19,20,21,0,64); ACCEPT(0x18,1);
    assert(live.ptt.ptt_input==73 && live.ptt.footswitch.antennas_post_delay==7 && live.ptt.computer.active==3);
    for(n=0;n<50;++n) { d[0]=2; reject(0x15,n,d); }
    healthy=0; assert(!configuration_apply(0x15,1,(uint8_t[]){7})); healthy=1;
    /* A five-slot upload must not accidentally enable S6, even if the
     * connected front panel supports it. Both older layouts still work. */
    for(i=CONFIG_SEGMENT_TUNE_VERSION;i<=CONFIG_FOLLOWER_VERSION;++i) {
        ACCEPT(0x12,(uint8_t)i);
        ACCEPT(0x16,8,0,5,0,1);
        reject(0x16,5,(uint8_t[]){8,0,6,0,1});
        reject(0x16,8,(uint8_t[]){9,0,5,0,0,0,0,0});
        memset(d,0,sizeof d); d[0]=6; d[1]=31;
        accept(0x14,d,1+BAND_MAX);
        d[1]=32; reject(0x14,1+BAND_MAX,d);
        assert(segment_tune_masks[0]==31);
    }
    assert(configuration_apply(0x12,1,(uint8_t[]){CONFIG_READ_VERSION}) && creates==6);
    d[1]=32; d[BAND_MAX]=63; accept(0x14,d,1+BAND_MAX);
    assert(segment_tune_masks[0]==32 && segment_tune_masks[BAND_MAX-1]==63);
    d[1]=64; reject(0x14,1+BAND_MAX,d);
    assert(segment_tune_masks[0]==32);
    assert(!configuration_apply(0x12,1,d) && !configuration_apply(0x11,1,0));
    assert(route_decode((uint8_t[]){1,12,255,0,3,255,25},7,10,route,&routes) && routes==2);
    assert(!route_decode((uint8_t[]){1,12,255,0,3,255},6,10,route,&routes) && routes==2);
    assert(route_decode(0,0,10,route,&routes) && routes==2);
    /* The layout must be acknowledged before any older firmware can be written. */
    reject(0x12,0,0); reject(0x12,1,(uint8_t[]){5});
    reject(0x12,2,(uint8_t[]){CONFIG_READ_VERSION,1}); assert(!startup_byte);
    ACCEPT(0x16,8,BAND_6M-1,5,4,0);
    reject(0x16,2,(uint8_t[]){7,BAND_6M-1}); /* Incomplete band cannot be saved. */
    for(i=0;i<5;++i) {
        unsigned low=50000+100*i,high=50100+100*i;
        uint8_t seg[]={9,BAND_6M-1,(uint8_t)i,(uint8_t)(low>>8),(uint8_t)low,(uint8_t)(high>>8),(uint8_t)high,3,(uint8_t)(i+1),255,5};
        accept(0x16,seg,sizeof seg);
    }
    assert(live.band.segment_count==5 && live.band.segments[4].high==50500);
    reject(0x16,2,(uint8_t[]){7,BAND_60M-1});
    ACCEPT(0x16,7,BAND_6M-1);
    ACCEPT(0x16,8,0,6,0,1);
    for(i=0;i<5;++i) ACCEPT(0x16,9,0,(uint8_t)i,6,(uint8_t)i,6,(uint8_t)(i+1),0);
    reject(0x16,2,(uint8_t[]){7,0}); /* S6 has not been supplied. */
    reject(0x16,8,(uint8_t[]){9,0,5,0,0,0,0,0});
    reject(0x16,8,(uint8_t[]){9,0,6,6,6,6,7,0});
    ACCEPT(0x16,9,0,5,6,5,6,6,3,7,255,1);
    assert(live.band.segment_count==6 && live.band.segments[5].low==0x605 &&
           live.band.segments[5].length==3 && live.band.segments[5].outputs[0]==7);
    ACCEPT(0x16,7,0);
    reject(0x16,5,(uint8_t[]){8,0,7,0,1});
    ACCEPT(0x15,10,BAND_6M-1,25,0,150,0x27,0x10);
    assert(live.settings.powermeter_address[BAND_6M-1]==25 && live.settings.powermeter_ref_power_limit[BAND_6M-1]==10000);
    reject(0x12,2,(uint8_t[]){CONFIG_READ_VERSION,1}); assert(!startup_byte); /* One saved band is not a complete upload. */
    /* An old table can be readable after a failed create. The failed
     * upload must stop before a read resets the fault or marks it ready. */
    fail_create=1; startup_byte=6;
    reject(0x12,1,(uint8_t[]){CONFIG_READ_VERSION});
    assert(!healthy && !startup_byte && creates==7);
    fail_create=0; fail_read=1;
    reject(0x12,1,(uint8_t[]){CONFIG_READ_VERSION});
    assert(!healthy && !startup_byte && creates==9);
    fail_read=0; ACCEPT(0x12,CONFIG_READ_VERSION);
    assert(creates==11 && !startup_byte);
    puts("Configuration: legacy write fixtures, bounded fields, invalid writes unchanged, EEPROM failure, submenu union and route validation passed");
    ACCEPT(0x14,4,3,1); assert(rx_preamp==3 && cat_usb==1);
    reject(0x14,2,(uint8_t[]){4,3});
    reject(0x14,3,(uint8_t[]){4,4,0}); reject(0x14,3,(uint8_t[]){4,0,2});
    assert(rx_preamp==3 && cat_usb==1);
    ACCEPT(0x14,4,0,0); assert(!rx_preamp && !cat_usb);
    {
        uint8_t features[4+BAND_MAX]={5,1,4,3};
        for(i=0;i<BAND_MAX;++i) features[4+i]=10+i;
        accept(0x14,features,sizeof features);
        assert(config_radio_features_valid(radio_features) && radio_features[3]==1 && radio_features[4]==4);
        reject(0x14,sizeof features-1u,features);
        features[1]=2; reject(0x14,sizeof features,features); features[1]=1;
        features[2]=61; reject(0x14,sizeof features,features); features[2]=4;
        features[3]=61; reject(0x14,sizeof features,features); features[3]=3;
        features[4+BAND_MAX-1]=201; reject(0x14,sizeof features,features);
    }
    return 0;
}
