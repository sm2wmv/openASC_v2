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
void main_update_ptt_status(void) { ++ptt_updates; }
void main_update_critical_list(void) { ++critical_updates; }
unsigned char main_get_powermeter_address(unsigned char band) { return band<9 ? meter_address : 0; }
void display_handler_repaint(void) { ++redraws; }
void display_handler_new_view_powermeter(void) { ++views; }
void usart_set_cat_mode(uint8_t enabled,uint8_t model) { (void)enabled; (void)model; }
void usart1_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
void usart3_init(unsigned int baud,unsigned char stop) { (void)baud; (void)stop; }
uint8_t usart_receive(uint8_t *byte) { (void)byte; return 0; }
uint8_t usart3_poll(const uint8_t *bytes,uint8_t n) { (void)bytes; (void)n; return 1; }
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
    puts("Radio interface: PTT/meter source changes, power view release, GPIO and frequency bounds passed");
    return 0;
}
