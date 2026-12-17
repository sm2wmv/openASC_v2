#include "front_panel/radio_interface.h"
#include "front_panel/main.h"
#include "front_panel/powermeter.h"
#include "front_panel/eeprom.h"
#include "front_panel/usart.h"
#include "front_panel/yaesu_cat.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct_status status;
struct_runtime_settings runtime_settings;
unsigned int main_flags;
uint8_t PORTJ, PORTG, PORTE;
static uint8_t meter_address;
unsigned char eeprom_get_rx_preamp(void) { return 0; }
void eeprom_set_rx_preamp(unsigned char setting) { (void)setting; }
unsigned char eeprom_get_cat_usb(void) { return 0; }
uint8_t usart3_control(uint8_t operation,uint8_t value) { (void)operation; (void)value; return 0; }
uint8_t usart_control_epoch(void) { return 0; }
static unsigned redraws, views, ptt_updates,critical_updates;
static const char *incoming;
static unsigned incoming_size,last_poll_size;
static uint8_t receive_loss,receive_tag;
static char last_poll[20];
static unsigned polls;
static uint32_t now;
static uint8_t poll_result=1,monitoring,saved_policy=1;
void main_update_ptt_status(void) { ++ptt_updates; }
void main_update_critical_list(void) { ++critical_updates; }
unsigned char main_get_powermeter_address(unsigned char band) { return band<9 ? meter_address : 0; }
void display_handler_repaint(void) { ++redraws; }
void display_handler_new_view_powermeter(void) { ++views; }
void usart_set_cat_mode(uint8_t enabled,uint8_t model) { (void)enabled; (void)model; }
void usart_set_cat_usb(uint8_t enabled) { (void)enabled; }
void usart3_poll_continue(uint8_t allowed,uint8_t transmitting) { (void)allowed; (void)transmitting; }
void usart1_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
void usart3_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
uint8_t usart_receive(uint8_t *byte) {
    if(receive_loss) { receive_loss=0; incoming=0; incoming_size=0; return 2; }
    if(incoming_size) {
        uint8_t tag=receive_tag; receive_tag=0;
        *byte=(uint8_t)*incoming++;
        if(!--incoming_size) incoming=0;
        return tag ? tag : 1;
    }
    if(!incoming || !*incoming) return 0;
    *byte=(uint8_t)*incoming++; return 1;
}
uint8_t usart3_poll(const uint8_t *bytes,uint8_t n) {
    assert(n<sizeof last_poll); memcpy(last_poll,bytes,n); last_poll[n]=0; last_poll_size=n; ++polls; return poll_result;
}
uint8_t usart_cat_monitoring(void) { return monitoring; }
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ (void)c; (void)n; (void)data; return 1; }
void eeprom_get_radio_settings_structure(struct_radio_settings *p) { memset(p,0,sizeof *p); }
unsigned char eeprom_get_radio_poll_policy(void) { return saved_policy; }
uint32_t event_queue_time(void) { return now; }
unsigned int band_ctrl_low_limit(unsigned char band) { return band==1 ? 1800 : band==BAND_60M ? 5300 : band==BAND_6M ? 50000 : 0; }
unsigned int band_ctrl_high_limit(unsigned char band) { return band==1 ? 2000 : band==BAND_60M ? 5500 : band==BAND_6M ? 54000 : 0; }
unsigned char band_ctrl_frequency_segment(unsigned char band,unsigned int frequency) {
    if(band==BAND_60M && frequency>=5300 && frequency<=5500) return 1;
    if(band!=1 || frequency<1800 || frequency>2000) return 0;
    return frequency<1900 ? 1 : 2;
}

static void bcd_60m_tests(void)
{
    struct_radio_settings *r=radio_settings_get_ptr();
    char info[64];
    r->radio_model=RADIO_MODEL_FTDX101; r->interface_type=RADIO_INTERFACE_BCD;
    r->cat_enabled=1; r->poll_interval=100; radio_interface_init();
    incoming="FT0;IF001005357000+000000200000;OI001007100000+000000200000;";
    radio_process_tasks();
    assert(!radio_get_current_band() && !radio_is_offline()); /* No BCD observation yet. */
    radio_set_current_band(BAND_40M);
    assert(radio_get_current_band()==BAND_60M && !radio_is_offline() && radio_get_band_portion()==1);
    now+=4999; assert(radio_get_current_band()==BAND_60M);
    incoming="FT0;"; radio_process_tasks(); ++now;
    assert(radio_get_current_band()==BAND_40M); /* A selector does not refresh frequency age. */
    incoming="IF001005357000+000000200000;"; radio_process_tasks();
    assert(radio_get_current_band()==BAND_60M);
    radio_set_current_band(BAND_6M); assert(radio_get_current_band()==BAND_6M);
    radio_set_current_band(0); assert(!radio_get_current_band() && radio_is_offline()); /* Yaesu zero stays off. */
    radio_set_current_band(BAND_40M); r->cat_enabled=0; assert(radio_get_current_band()==BAND_40M);
    r->cat_enabled=1; radio_communicaton_timeout(); assert(radio_get_current_band()==BAND_40M);
    incoming="FT0;IF001007100000+000000200000;"; radio_process_tasks();
    assert(radio_get_current_band()==BAND_40M);

    r->radio_model=RADIO_MODEL_ELECRAFT_K3; radio_interface_init();
    radio_set_current_band(0); assert(radio_is_offline());
    snprintf(info,sizeof info,"IF%011lu     %+05d%c%c 00%c2%c0%c001 ;",5357000ul,0,'0','0','0','0','0');
    incoming=info; radio_process_tasks(); incoming="FA00005357000;FB00007100000;"; radio_process_tasks();
    assert(radio_get_current_band()==BAND_60M && !radio_is_offline());
    radio_set_current_band(BAND_40M); assert(radio_get_current_band()==BAND_60M);
    radio_set_current_band(0); now+=5000;
    assert(!radio_get_current_band() && radio_is_offline());
    incoming="FA00005357000;"; radio_process_tasks();
    assert(radio_get_current_band()==BAND_60M && !radio_is_offline());
    incoming="FA00007100000;"; radio_process_tasks(); assert(radio_is_offline());
    incoming="FA00005357000;"; radio_process_tasks(); r->cat_enabled=0; assert(radio_is_offline());
    r->cat_enabled=1; radio_communicaton_timeout(); assert(radio_is_offline());
}

static void watchdog_tests(void)
{
    struct_radio_settings *settings=radio_settings_get_ptr();
    unsigned i,mode,band_mode;
    const uint32_t timeout=RADIO_POLL_RESPONSE_MS*RADIO_POLL_MISSED_LIMIT;
    settings->radio_model=RADIO_MODEL_KENWOOD; settings->cat_enabled=1;
    settings->interface_type=RADIO_INTERFACE_CAT_POLL; settings->poll_interval=100;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    radio_interface_init(); assert(!radio_poll_status());
    incoming="IF00001850000;"; radio_process_tasks(); assert(radio_get_current_band()==1);
    for(i=1;i<10;++i) {
        now+=RADIO_POLL_RESPONSE_MS; radio_process_tasks(); radio_poll_status();
        assert(radio_get_current_band()==1 && !main_flags);
    }
    now+=RADIO_POLL_RESPONSE_MS-1; radio_process_tasks(); assert(radio_get_current_band()==1);
    ++now; radio_process_tasks(); assert(!radio_get_current_band() && !radio_get_current_freq());
    assert(main_flags&(1u<<FLAG_POLL_RADIO)); main_flags=0;
    /* A valid reply restores frequency and unchanged valid replies keep it live. */
    radio_poll_status(); incoming="IF00001850000;"; radio_process_tasks();
    now+=timeout-1; incoming="IF00001850000;"; radio_process_tasks();
    now+=timeout-1; radio_process_tasks(); assert(radio_get_current_band()==1);
    /* Unrelated, malformed or partial traffic is not a frequency response. */
    incoming="ID123;IFbad;IF0000185"; radio_process_tasks(); ++now; radio_process_tasks();
    assert(!radio_get_current_band() && main_flags); main_flags=0;
    /* No physical retry is permitted if UART ownership is stuck; still expire. */
    radio_interface_init(); poll_result=0; assert(radio_poll_status());
    incoming="IF00001850000;"; radio_process_tasks();
    for(i=0;i<10;++i) { now+=RADIO_POLL_RESPONSE_MS; radio_poll_status(); radio_process_tasks(); }
    assert(!radio_get_current_band() && main_flags); main_flags=0; poll_result=1;
    /* Both TX policies pause the watchdog in Auto and Manual; the disabled
     * policy permits read-only polls but cannot release a band during TX. */
    for(band_mode=0;band_mode<=1;++band_mode) for(mode=0;mode<=1;++mode) {
        runtime_settings.band_change_mode=band_mode;
        radio_interface_set_no_poll_tx(mode); assert(radio_interface_get_no_poll_tx()==mode);
        radio_interface_init(); radio_poll_status(); incoming="IF00001850000;"; radio_process_tasks();
        now+=timeout-1; radio_process_tasks();
        radio_tx_active(); polls=0;
        assert(!!radio_poll_allowed()==!mode); assert(!!radio_poll_status()==!!mode); assert(polls==!mode);
        now+=timeout*5; radio_process_tasks(); assert(radio_get_current_band()==1 && !main_flags);
        radio_tx_deactive(); now+=timeout-1; radio_process_tasks(); assert(radio_get_current_band()==1);
        ++now; radio_process_tasks(); assert(!radio_get_current_band() && main_flags); main_flags=0;
    }
    /* Clock rollover and the slowest configured interval get a full allowance. */
    settings->poll_interval=255; now=UINT32_MAX-1000; radio_interface_init(); radio_poll_status();
    incoming="IF00001850000;"; radio_process_tasks();
    now+=25500-1; radio_process_tasks(); assert(radio_get_current_band()==1);
    ++now; radio_process_tasks(); assert(!radio_get_current_band()); main_flags=0;
    for(mode=0;mode<5;++mode) {
        settings->cat_enabled=1; settings->interface_type=RADIO_INTERFACE_CAT_POLL;
        runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO; monitoring=0;
        radio_interface_init(); radio_poll_status(); incoming="IF00001850000;"; radio_process_tasks();
        if(mode==0) settings->interface_type=RADIO_INTERFACE_CAT_MON;
        if(mode==1) settings->interface_type=RADIO_INTERFACE_BCD;
        if(mode==2) runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
        if(mode==3) settings->cat_enabled=0;
        if(mode==4) monitoring=1;
        now+=100000; radio_process_tasks();
        if(mode==2) { assert(!radio_get_current_band() && radio_is_offline() && main_flags); main_flags=0; }
        else assert(radio_get_current_band()==1 && !main_flags);
    }
    monitoring=0; runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    settings->interface_type=RADIO_INTERFACE_BCD; radio_interface_init(); assert(!radio_is_offline());
    radio_set_current_band(0); assert(radio_is_offline()); /* Fresh BCD None, not the initial unknown zero. */
    radio_set_current_band(1); assert(!radio_is_offline());
    radio_set_current_band(255); assert(!radio_is_offline()); /* Invalid observations cannot replace a live band. */
    /* Allowing CAT polls in TX does not permit BCD requests during TX. */
    radio_interface_set_no_poll_tx(0); settings->interface_type=RADIO_INTERFACE_BCD;
    radio_tx_active(); assert(radio_poll_allowed() && !radio_poll_status()); radio_tx_deactive();
    saved_policy=1; radio_interface_load_eeprom(); assert(radio_interface_get_no_poll_tx()==1);
    saved_policy=0; radio_interface_load_eeprom(); assert(radio_interface_get_no_poll_tx()==0);
}


void eeprom_get_radio_features(unsigned char *enabled,unsigned char *f,unsigned char *s) { *enabled=*f=0; *s=3; }
unsigned char eeprom_get_band_power(unsigned char b) { (void)b; return 0; }
void eeprom_set_radio_power_enabled(unsigned char v) { (void)v; }
void frequency_display_init(uint8_t f,uint8_t s) { (void)f; (void)s; }
void main_update_status_field(void) {}

int main(void)
{
    unsigned model;
    struct_radio_settings *settings=radio_settings_get_ptr();
    char info[80];
    assert(radio_freq_to_band(5300)==BAND_60M && radio_freq_to_band(5500)==BAND_60M);
    assert(radio_freq_to_band(50000)==BAND_6M && radio_freq_to_band(54000)==BAND_6M);
    assert(!radio_freq_to_band(0) && !radio_freq_to_band(5501) && !radio_freq_to_band(54001));
    status.selected_band=1; runtime_settings.radio_ptt_output=1;
    powermeter_init(100,50);
    runtime_settings.powermeter_address=5;
    radio_ptt_active(); assert(powermeter_is_active() && (radio_get_ptt_status()&1) && (PORTJ&8));
    /* The menu can change the meter source while PTT is held. Returning to
     * AUTO with no configured meter must still leave the power view on release. */
    runtime_settings.powermeter_address=0;
    radio_ptt_deactive(); assert(!powermeter_is_active() && !radio_get_ptt_status() && !(PORTJ&8));
    assert(views==2);
    radio_ptt_active(); assert(!powermeter_is_active()); radio_ptt_deactive();
    meter_address=8;
    radio_ptt_active(); assert(powermeter_is_active());
    radio_tx_active(); radio_amp_ptt_active();
    radio_ptt_deactive(); assert(!powermeter_is_active());
    radio_tx_deactive(); radio_amp_ptt_deactive(); assert(!radio_get_ptt_status());
    assert(redraws && ptt_updates && critical_updates==1);
    assert(radio_freq_to_band(1800)==1 && radio_freq_to_band(2000)==1 && !radio_freq_to_band(2001));
    for(model=RADIO_MODEL_FT2000;model<=RADIO_MODEL_TS590;++model) {
        settings->radio_model=(uint8_t)model; settings->cat_enabled=1; settings->interface_type=RADIO_INTERFACE_CAT_POLL;
        settings->baudrate=RADIO_SERIAL_BAUDRATE_9600; settings->stopbits=1;
        radio_interface_init(); assert(!radio_get_current_freq());
        assert(!radio_poll_status());
        assert(!strcmp(last_poll,model<=RADIO_MODEL_FTDX101 ? "FT;IF;OI;" : model==RADIO_MODEL_ELECRAFT_K3 ? "IF;FA;FB;" : "IF;FA;FB;FT;"));
        if(model==RADIO_MODEL_FTDX101) incoming="FT1;IF001014175000+000000200000;OI001001899500+100001200000;";
        else if(model==RADIO_MODEL_FT2000) incoming="FT1;IF00114175000+000000200000;OI00101899500+100001200000;";
        else {
            snprintf(info,sizeof info,"IF%011lu     %+05d%c%c 00%c2%c0%c001 ;",14175000ul,1000,'0','1','0','0','1');
            incoming=info; radio_process_tasks(); incoming="FA00014175000;FB00001899500;FT1;";
        }
        radio_process_tasks(); radio_process_tasks();
        assert(radio_get_current_freq()==1900 && radio_get_current_band()==1 && radio_get_band_portion()==BAND_HIGH);
        polls=0; settings->interface_type=RADIO_INTERFACE_CAT_MON;
        assert(radio_poll_status() && !polls); /* Monitor mode never generates a query. */
        incoming=model==RADIO_MODEL_FT2000 ? "FB01850000;" : model==RADIO_MODEL_FTDX101 ? "FB001850000;" : "FB00001850000;";
        radio_process_tasks(); assert(radio_get_current_freq()==1851 && radio_get_band_portion()==BAND_LOW);
        incoming="FT2;"; radio_process_tasks(); assert(!radio_get_current_freq() && !radio_get_current_band());
        receive_loss=1; radio_process_tasks(); incoming="FT1;"; radio_process_tasks();
        assert(!radio_get_current_freq()); /* Receive loss must invalidate cached frequencies and offsets. */
        settings->interface_type=RADIO_INTERFACE_CAT_POLL;
        radio_tx_active(); assert(radio_poll_status() && !polls); radio_tx_deactive();
    }
    settings->radio_model=RADIO_MODEL_ICOM_TX; settings->civ_addr=0x94;
    radio_interface_init(); assert(!radio_poll_status() && last_poll_size==7);
    assert(!memcmp(last_poll,(uint8_t[]){0xfe,0xfe,0x94,0xe1,0x1c,3,0xfd},7));
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0xe1,0x94,0x1c,3,0x99,0x99,0x89,1,0,0xfd}; incoming_size=12;
    radio_process_tasks(); assert(radio_get_current_freq()==1899 && radio_get_current_band()==1);
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0xe0,0x94,3,0,0,7,0,0,0xfd}; incoming_size=11;
    radio_process_tasks(); assert(radio_get_current_freq()==1899); /* RX VFO cannot replace TX. */
    polls=0; settings->interface_type=RADIO_INTERFACE_CAT_MON;
    assert(radio_poll_status() && !polls);
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0,0x94,0x1c,3,0,0,0x90,1,0,0xfd}; incoming_size=12;
    radio_process_tasks(); assert(radio_get_current_freq()==1900 && radio_get_band_portion()==BAND_HIGH);
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0xe1,0x94,0xfa,0xfd}; incoming_size=6;
    radio_process_tasks(); assert(!radio_get_current_freq() && !radio_get_current_band());
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0,0x94,0x1c,3,0,0,0x90,1,0,0xfd}; incoming_size=12;
    radio_process_tasks(); receive_loss=1; radio_process_tasks(); assert(!radio_get_current_freq());
    settings->interface_type=RADIO_INTERFACE_CAT_POLL;
    settings->radio_model=RADIO_MODEL_ICOM; settings->civ_addr=0x98;
    radio_interface_init(); assert(!radio_poll_status() && last_poll_size==6);
    assert(!memcmp(last_poll,(uint8_t[]){0xfe,0xfe,0x98,0xe1,3,0xfd},6));
    incoming=(const char*)(uint8_t[]){0xfe,0xfe,0xe1,0x98,3,0,0,0x80,1,0,0xfd}; incoming_size=11;
    radio_process_tasks(); assert(radio_get_current_freq()==1800);
    /* Preserve stored IDs while enabling only MP/MKV/2000. */
    settings->radio_model=RADIO_MODEL_FT1000; radio_interface_init(); polls=0;
    assert(radio_poll_status() && !polls);
    incoming="IF00014175000;"; radio_process_tasks(); assert(!radio_get_current_freq());
    for(model=RADIO_MODEL_FT1000MP;model<=RADIO_MODEL_FT1000MKV;++model) {
        uint8_t vfos[32]={0};
        settings->radio_model=model; settings->interface_type=RADIO_INTERFACE_CAT_POLL; radio_interface_init();
        assert(!radio_poll_status() && last_poll_size==10);
        assert(!memcmp(last_poll,(uint8_t[]){0,0,0,0,0xfa,0,0,0,3,0x10},10));
        incoming=(const char*)(uint8_t[]){1,0x20,0,3,0x93}; incoming_size=5; receive_tag=USART_RX_BINARY+YAESU_FLAGS5;
        radio_process_tasks(); assert(!radio_get_current_freq());
        memcpy(vfos+17,(uint8_t[]){0,0x2e,0x63,0},4);
        incoming=(const char*)vfos; incoming_size=32; receive_tag=USART_RX_BINARY+YAESU_VFOS;
        radio_process_tasks(); assert(radio_get_current_freq()==1900 && radio_get_current_band()==1);
        polls=0; settings->interface_type=RADIO_INTERFACE_CAT_MON; assert(radio_poll_status() && !polls);
        receive_loss=1; radio_process_tasks(); assert(!radio_get_current_freq());
        settings->interface_type=RADIO_INTERFACE_CAT_POLL;
    }
    for(model=RADIO_MODEL_FT1000MP;model<=RADIO_MODEL_MAX;++model) {
        unsigned mode;
        settings->radio_model=model;
        for(mode=RADIO_INTERFACE_MANUAL;mode<=RADIO_INTERFACE_BCD;mode+=RADIO_INTERFACE_BCD) {
            settings->interface_type=mode; radio_interface_init(); radio_set_current_band(1);
            radio_process_tasks(); assert(radio_get_current_band()==1);
            receive_loss=1; radio_process_tasks(); assert(radio_get_current_band()==1);
        }
    }
    bcd_60m_tests();
    watchdog_tests();
    puts("Radio interface: TX polling policy, ten missed windows, valid reply recovery, TX pause, passive modes, wrap and PTT/meter passed");
    return 0;
}
