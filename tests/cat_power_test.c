#include "front_panel/cat_power.h"
#include "front_panel/usart.h"
#include "front_panel/radio_interface.h"
#include "front_panel/main.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
static uint32_t now;
static uint8_t transmitting,cat=1,preamp,epoch,powers[BAND_MAX],saved_enabled;
static uint8_t last_operation,last_value,queue_ok=1;
static unsigned commands,updates;
uint32_t event_queue_time(void) { return now; }
uint8_t usart_control_epoch(void) { return epoch; }
uint8_t usart3_control(uint8_t operation,uint8_t value)
{
    assert(!transmitting);
    if(!queue_ok) return 0;
    last_operation=operation; last_value=value; ++commands; return 1;
}
unsigned char radio_control_tx_context(void) { return usart3_control(CAT_CONTROL_TX_CONTEXT,0); }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char radio_get_cat_enabled(void) { return cat; }
uint8_t cat_preamp_busy(void) { return preamp; }
unsigned char eeprom_get_band_power(unsigned char b) { return b && b<=BAND_MAX ? powers[b-1u] : 0; }
void eeprom_set_radio_power_enabled(unsigned char v) { saved_enabled=v; }
void main_update_ptt_status(void) { ++updates; }
void main_update_status_field(void) {}
static void poll(void) { now+=300; cat_power_poll(transmitting,now); }
static void reply(const char *text) { cat_power_frame((const uint8_t*)text,(uint8_t)strlen(text)); }
static void start(uint8_t model,uint8_t watts)
{
    memset(powers,0,sizeof powers); powers[0]=watts; powers[1]=25;
    transmitting=preamp=epoch=0; cat=queue_ok=1; commands=0;
    status.selected_band=1; cat_power_init(model,1); cat_power_band_changed(1);
}
static void context(void)
{
    poll(); assert(last_operation==CAT_CONTROL_TX_CONTEXT && cat_power_inhibited());
    cat_power_frequency(1);
}
static void retry_test(void)
{
    unsigned before,i;
    start(RADIO_MODEL_FTDX101,50); context(); poll(); reply("PC025");
    before=commands; powers[0]=100; /* An edit must not change this band's pending target. */
    now+=4999; cat_power_poll(0,now);
    assert(commands==before && cat_power_status()==CAT_POWER_FAILED && cat_power_inhibited());
    ++now; cat_power_poll(0,now);
    assert(commands==before+1 && last_operation==CAT_CONTROL_TX_CONTEXT && cat_power_inhibited());
    cat_power_frequency(1); poll(); assert(last_value==50); reply("PC050"); context();
    assert(cat_power_status()==CAT_POWER_CONFIRMED && !cat_power_inhibited());
    before=commands; now+=60000; poll(); assert(commands==before);

    start(RADIO_MODEL_FTDX101,50); poll(); now+=2000; cat_power_poll(0,now);
    for(i=0;i<3;++i) {
        assert(cat_power_status()==CAT_POWER_FAILED && cat_power_inhibited());
        before=commands; now+=4999; cat_power_poll(0,now); assert(commands==before);
        ++now; cat_power_poll(0,now);
        assert(commands==before+1 && last_operation==CAT_CONTROL_TX_CONTEXT && cat_power_inhibited());
        now+=2000; cat_power_poll(0,now); assert(commands==before+1);
    }
    transmitting=1; before=commands; now+=60000; cat_power_poll(1,now);
    assert(commands==before && cat_power_status()==CAT_POWER_FAILED);
    transmitting=0; now+=4999; cat_power_poll(0,now); assert(commands==before);
    ++now; preamp=1; cat_power_poll(0,now); assert(commands==before);
    now+=10000; cat_power_poll(0,now); assert(commands==before);
    preamp=0; cat_power_poll(0,now); assert(commands==before+1 && cat_power_inhibited());
    cat_power_frequency(1); poll(); reply("PC050"); context(); assert(!cat_power_inhibited());

    start(RADIO_MODEL_FTDX101,50); poll(); cat_power_lost(); before=commands;
    cat_power_set_enabled(0); now+=60000; poll(); assert(commands==before && !cat_power_inhibited());
    cat_power_set_enabled(1); poll(); cat_power_lost(); before=commands;
    cat_power_band_changed(0); now+=60000; poll(); assert(commands==before && !cat_power_inhibited());
    cat_power_band_changed(1); poll(); cat_power_lost();
    status.selected_band=2; cat_power_band_changed(2); poll(); cat_power_frequency(2); poll();
    assert(last_value==25); reply("PC025"); poll(); cat_power_frequency(2); assert(!cat_power_inhibited());

    now=UINT32_MAX-2000u; start(RADIO_MODEL_FTDX101,50); poll(); cat_power_lost();
    before=commands; now+=4999; cat_power_poll(0,now); assert(commands==before);
    ++now; cat_power_poll(0,now); assert(commands==before+1 && cat_power_inhibited());
    cat_power_frequency(1); poll(); reply("PC050"); context(); assert(!cat_power_inhibited());
}
int main(void)
{
    unsigned before;
    start(RADIO_MODEL_FTDX101,50); context(); poll();
    assert(last_operation==CAT_CONTROL_SET_POWER && last_value==50);
    reply("PC050"); assert(cat_power_inhibited()); context();
    assert(cat_power_status()==CAT_POWER_CONFIRMED && !cat_power_inhibited());
    before=commands; reply("PC100"); now+=100000; poll(); cat_power_lost();
    assert(commands==before && !cat_power_inhibited()); /* Later knob/CAT loss is ignored. */
    status.selected_band=2; cat_power_band_changed(2); poll(); cat_power_frequency(2); poll();
    assert(last_value==25); reply("PC025"); poll(); cat_power_frequency(2); assert(!cat_power_inhibited());

    start(RADIO_MODEL_FTDX101,150); context(); poll(); reply("PC100");
    assert(cat_power_status()==CAT_POWER_FAILED);
    cat_power_set_enabled(0); assert(!saved_enabled && !cat_power_inhibited());
    cat_power_set_enabled(1); assert(saved_enabled && cat_power_inhibited());
    context(); poll(); reply("?"); assert(cat_power_status()==CAT_POWER_FAILED);

    start(RADIO_MODEL_FTDX101,50); poll(); now+=2000; cat_power_poll(0,now);
    assert(cat_power_status()==CAT_POWER_FAILED); /* No radio reply, no PTT release. */
    start(RADIO_MODEL_FTDX101,50); context(); ++epoch; poll();
    assert(last_operation==CAT_CONTROL_TX_CONTEXT); /* Logger changed context: recheck before write. */
    cat_power_frequency(1); poll(); reply("PC05x"); now+=2000; cat_power_poll(0,now);
    assert(cat_power_status()==CAT_POWER_FAILED);
    start(RADIO_MODEL_FTDX101,50); context(); poll();
    status.selected_band=2; cat_power_band_changed(2); reply("PC050");
    assert(cat_power_inhibited()); poll(); cat_power_frequency(2); poll(); assert(last_value==25);
    reply("PC025"); poll(); cat_power_frequency(1); assert(cat_power_status()==CAT_POWER_FAILED);
    cat_power_band_changed(0); assert(!cat_power_inhibited());

    start(RADIO_MODEL_FTDX101,50); transmitting=1; before=commands;
    now+=60000; poll(); assert(commands==before && cat_power_inhibited());
    cat_power_set_enabled(0); assert(cat_power_enabled());
    transmitting=0; context(); poll(); reply("PC050"); context(); assert(!cat_power_inhibited());
    start(RADIO_MODEL_FTDX101,50); queue_ok=0; now+=12000; poll(); assert(cat_power_status()==CAT_POWER_FAILED);
    start(RADIO_MODEL_FTDX101,50); preamp=1; poll(); assert(!commands); preamp=0; context();
    start(RADIO_MODEL_FTDX101,0); poll(); assert(!commands && !cat_power_inhibited());
    start(RADIO_MODEL_FT2000,50); assert(cat_power_status()==CAT_POWER_FAILED && !commands);
    start(RADIO_MODEL_FTDX101,4); assert(cat_power_status()==CAT_POWER_FAILED);
    start(RADIO_MODEL_ELECRAFT_K3,111); assert(cat_power_status()==CAT_POWER_FAILED);
    start(RADIO_MODEL_FTDX101,50); cat=0; cat_power_band_changed(1); assert(cat_power_status()==CAT_POWER_FAILED);

    start(RADIO_MODEL_ELECRAFT_K3,50); context(); poll(); assert(last_operation==CAT_CONTROL_IC);
    reply("IC\x80\x80\x80\x80\x80"); poll(); assert(last_operation==CAT_CONTROL_SET_POWER && last_value==50);
    reply("PC0501"); context(); assert(cat_power_status()==CAT_POWER_CONFIRMED);
    start(RADIO_MODEL_ELECRAFT_K3,5); context(); poll(); reply("IC\x80\x80\x80\x80\x80");
    poll(); assert(last_operation==CAT_CONTROL_SET_POWER && last_value==5);
    reply("PC0500"); context(); assert(!cat_power_inhibited());
    start(RADIO_MODEL_ELECRAFT_K3,50); context(); poll(); reply("IC\x80\x80\x80\x80\x80");
    poll(); reply("PC1200"); assert(cat_power_status()==CAT_POWER_FAILED); /* QRP limit must not verify 50 W. */
    start(RADIO_MODEL_ELECRAFT_K3,5); context(); poll(); reply("IC\x90\x80\x80\x80\x80");
    assert(cat_power_status()==CAT_POWER_FAILED); /* mW mode must not be interpreted as watts. */
    start(RADIO_MODEL_ELECRAFT_K3,5); context(); poll(); reply("IC\xc0\x80\x80\x80\x80");
    assert(cat_power_status()==CAT_POWER_FAILED); /* BSET makes other IC flags unreliable. */
    start(RADIO_MODEL_ELECRAFT_K3,50); context(); poll(); reply("IC\x80\x80\x80\x80\x80");
    poll(); assert(last_operation==CAT_CONTROL_SET_POWER && last_value==50);
    reply("PC050"); context(); assert(!cat_power_inhibited());

    now=UINT32_MAX-400u; start(RADIO_MODEL_FTDX101,50); context(); poll(); reply("PC050"); context();
    assert(!cat_power_inhibited() && updates);
    retry_test();
    puts("CAT power: verified band/power, bounded automatic recovery, independent inhibit, manual changes ignored, K3 units/PA preservation, TX, timeout, malformed/late replies, supersession, logger races and wrap passed");
    return 0;
}
