#include "front_panel/radio_interface.h"
#include "front_panel/main.h"
#include "front_panel/powermeter.h"
#include "front_panel/eeprom.h"
#include "front_panel/usart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct_status status;
struct_runtime_settings runtime_settings;
uint8_t PORTJ, PORTG, PORTE;
static uint8_t meter_address;
static unsigned redraws, views, ptt_updates,critical_updates;
static const char *incoming;
static unsigned incoming_size,last_poll_size;
static uint8_t receive_loss;
static char last_poll[20];
static unsigned polls;
void main_update_ptt_status(void) { ++ptt_updates; }
void main_update_critical_list(void) { ++critical_updates; }
unsigned char main_get_powermeter_address(unsigned char band) { return band<9 ? meter_address : 0; }
void display_handler_repaint(void) { ++redraws; }
void display_handler_new_view_powermeter(void) { ++views; }
void usart_set_cat_mode(uint8_t enabled,uint8_t model) { (void)enabled; (void)model; }
void usart1_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
void usart3_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
uint8_t usart_receive(uint8_t *byte) {
    if(receive_loss) { receive_loss=0; incoming=0; incoming_size=0; return 2; }
    if(incoming_size) {
        *byte=(uint8_t)*incoming++;
        if(!--incoming_size) incoming=0;
        return 1;
    }
    if(!incoming || !*incoming) return 0;
    *byte=(uint8_t)*incoming++; return 1;
}
uint8_t usart3_poll(const uint8_t *bytes,uint8_t n) {
    assert(n<sizeof last_poll); memcpy(last_poll,bytes,n); last_poll[n]=0; last_poll_size=n; ++polls; return 1;
}
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ (void)c; (void)n; (void)data; return 1; }
void eeprom_get_radio_settings_structure(struct_radio_settings *p) { memset(p,0,sizeof *p); }
uint32_t event_queue_time(void) { return 0; }
unsigned int band_ctrl_get_low_portion_low(unsigned char band) { return band==1 ? 1800 : 0; }
unsigned int band_ctrl_get_low_portion_high(unsigned char band) { return band==1 ? 1900 : 0; }
unsigned int band_ctrl_get_high_portion_low(unsigned char band) { return band==1 ? 1900 : 0; }
unsigned int band_ctrl_get_high_portion_high(unsigned char band) { return band==1 ? 2000 : 0; }

int main(void)
{
    unsigned model;
    struct_radio_settings *settings=radio_settings_get_ptr();
    char info[80];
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
    for(model=RADIO_MODEL_FTDX101;model<=RADIO_MODEL_TS590;++model) {
        settings->radio_model=(uint8_t)model; settings->cat_enabled=1; settings->interface_type=RADIO_INTERFACE_CAT_POLL;
        settings->baudrate=RADIO_SERIAL_BAUDRATE_9600; settings->stopbits=1;
        radio_interface_init(); assert(!radio_get_current_freq());
        assert(!radio_poll_status());
        assert(!strcmp(last_poll,model==RADIO_MODEL_FTDX101 ? "FT;IF;OI;" : model==RADIO_MODEL_ELECRAFT_K3 ? "IF;FA;FB;" : "IF;FA;FB;FT;"));
        if(model==RADIO_MODEL_FTDX101) incoming="FT1;IF001014175000+000000200000;OI001001899500+100001200000;";
        else {
            snprintf(info,sizeof info,"IF%011lu     %+05d%c%c 00%c2%c0%c001 ;",14175000ul,1000,'0','1','0','0','1');
            incoming=info; radio_process_tasks(); incoming="FA00014175000;FB00001899500;FT1;";
        }
        radio_process_tasks(); radio_process_tasks();
        assert(radio_get_current_freq()==1900 && radio_get_current_band()==1 && radio_get_band_portion()==BAND_HIGH);
        polls=0; settings->interface_type=RADIO_INTERFACE_CAT_MON;
        assert(radio_poll_status() && !polls); /* Monitor mode never generates a query. */
        incoming=model==RADIO_MODEL_FTDX101 ? "FB001850000;" : "FB00001850000;";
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
    /* Existing Yaesu IDs must stay readable, but currently have no poll/parser.
     * Configurator labels them unavailable instead of claiming support. */
    for(model=RADIO_MODEL_FT1000;model<=RADIO_MODEL_FT2000;++model) {
        settings->radio_model=model; radio_interface_init(); polls=0;
        assert(radio_poll_status() && !polls);
        incoming="IF00014175000;"; radio_process_tasks(); assert(!radio_get_current_freq());
    }
    for(model=RADIO_MODEL_FTDX101;model<=RADIO_MODEL_MAX;++model) {
        unsigned mode;
        settings->radio_model=model;
        for(mode=RADIO_INTERFACE_MANUAL;mode<=RADIO_INTERFACE_BCD;mode+=RADIO_INTERFACE_BCD) {
            settings->interface_type=mode; radio_interface_init(); radio_set_current_band(1);
            radio_process_tasks(); assert(radio_get_current_band()==1);
            receive_loss=1; radio_process_tasks(); assert(radio_get_current_band()==1);
        }
    }
    puts("Radio interface: PTT/meter source changes, power view release, GPIO and frequency bounds passed");
    return 0;
}
