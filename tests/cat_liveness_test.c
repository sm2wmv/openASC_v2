/* Exercise real UART ownership, CAT decoding and the foreground watchdog. */
#include <avr/io.h>
#include "front_panel/radio_interface.h"
#include "front_panel/usart.h"
#include "front_panel/main.h"
#include "front_panel/cat_preamp.h"
#include "front_panel/cat_power.h"
#include "internal_comm_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
unsigned int main_flags;
uint8_t PORTJ,PORTG,PORTE,UCSR0A,UCSR0B,UCSR0C,UBRR0H,UBRR0L;
uint8_t UCSR1A,UCSR1B,UCSR1C,UDR1,UBRR1H,UBRR1L;
uint8_t UCSR3A,UCSR3B,UCSR3C,UDR3,UBRR3H,UBRR3L;
void USART1_RX_vect(void); void USART3_RX_vect(void);
void USART1_UDRE_vect(void); void USART3_UDRE_vect(void);
static uint32_t now;
static char radio_wire[512],pc_wire[512];
static unsigned radio_size,pc_size;
static unsigned bcd_requests;
uint32_t event_queue_time(void) { return now; }
void main_update_ptt_status(void) {}
void main_update_critical_list(void) {}
unsigned char main_get_powermeter_address(unsigned char band) { (void)band; return 0; }
void display_handler_repaint(void) {}
void display_handler_new_view_powermeter(void) {}
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ if(c==INT_COMM_GET_BAND_BCD_STATUS) ++bcd_requests; (void)n; (void)data; return 1; }
void eeprom_get_radio_settings_structure(struct_radio_settings *p) {
    memset(p,0,sizeof *p); p->radio_model=RADIO_MODEL_FTDX101; p->interface_type=RADIO_INTERFACE_BCD;
    p->cat_enabled=1; p->baudrate=RADIO_SERIAL_BAUDRATE_9600; p->stopbits=1; p->poll_interval=100;
}
unsigned char eeprom_get_radio_poll_policy(void) { return 1; }
static uint8_t saved_preamp=3;
static unsigned preamp_saves;
unsigned char eeprom_get_rx_preamp(void) { return saved_preamp; }
void eeprom_set_rx_preamp(unsigned char setting) { assert(setting<=3); saved_preamp=setting; ++preamp_saves; }
unsigned char eeprom_get_cat_usb(void) { return 1; }
unsigned int band_ctrl_low_limit(unsigned char band) { return band==1 ? 1800 : 0; }
unsigned int band_ctrl_high_limit(unsigned char band) { return band==1 ? 2000 : 0; }
unsigned char band_ctrl_frequency_segment(unsigned char band,unsigned int frequency) {
    if(band!=1 || frequency<1800 || frequency>2000) return 0;
    return frequency<1900 ? 1 : 2;
}
static void drain(void)
{
    while(UCSR1B&(1u<<UDRIE1)) { USART1_UDRE_vect(); assert(pc_size+1<sizeof pc_wire); pc_wire[pc_size++]=(char)UDR1; }
    while(UCSR3B&(1u<<UDRIE3)) { USART3_UDRE_vect(); assert(radio_size+1<sizeof radio_wire); radio_wire[radio_size++]=(char)UDR3; }
    pc_wire[pc_size]=radio_wire[radio_size]=0;
    UCSR1A=1u<<TXC1; UCSR3A=1u<<TXC3;
}
static void clear_wires(void) { pc_size=radio_size=0; pc_wire[0]=radio_wire[0]=0; }
static void from_radio(const char *s)
{
    while(*s) { UCSR3A=0; UDR3=(uint8_t)*s++; USART3_RX_vect(); radio_process_tasks(); drain(); }
}
static void from_pc(const char *s)
{
    while(*s) { UCSR1A=0; UDR1=(uint8_t)*s++; USART1_RX_vect(); drain(); }
}
static void advance(unsigned ms)
{
    while(ms--) { ++now; usart_1ms_tick(); radio_process_tasks(); }
}
static void start(unsigned char model,const char *auto_info)
{
    struct_radio_settings *r=radio_settings_get_ptr();
    memset(r,0,sizeof *r); r->radio_model=model; r->interface_type=RADIO_INTERFACE_CAT_POLL;
    r->cat_enabled=1; r->baudrate=RADIO_SERIAL_BAUDRATE_9600; r->stopbits=1; r->poll_interval=100;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    main_flags=0; radio_interface_set_no_poll_tx(1); radio_interface_init(); clear_wires();
    advance(100); assert(radio_poll_status()); drain(); assert(!strcmp(radio_wire,"AI;"));
    from_radio(auto_info); assert(!pc_size); clear_wires(); advance(100);
    assert(!radio_poll_status()); drain();
}
static void bcd_exchange(const char *command,const char *reply)
{
    advance(24); drain(); assert(!pc_size && !radio_size);
    advance(1); drain(); /* The full enable/restore sequence uses 25 ms gaps. */
    if(strcmp(pc_wire,command) || radio_size) fprintf(stderr,"BCD expected <%s> USB <%s> radio <%s>\n",command,pc_wire,radio_wire);
    assert(!strcmp(pc_wire,command) && !radio_size); clear_wires();
    if(cat_preamp_busy()) { unsigned before=bcd_requests; assert(!radio_poll_status() && bcd_requests==before+1); }
    from_pc(reply); radio_process_tasks(); drain();
    assert(!pc_size && !radio_size && radio_get_current_band()==2 && !radio_is_offline());
}
static void bcd_preamp_test(void)
{
    radio_interface_load_eeprom(); radio_interface_init(); clear_wires(); main_flags=0;
    radio_set_current_band(2); status.selected_rx_antenna=1;
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA0;","PA01;");
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA02;PA0;","PA02;");
    assert(!cat_preamp_busy() && radio_get_current_band()==2);
    status.selected_rx_antenna=0;
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA0;","PA02;");
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA01;PA0;","PA01;");
    // Neither CAT silence nor UART corruption is evidence of a BCD band change.
    advance(60000); assert(radio_get_current_band()==2 && !main_flags);
    UCSR1A=1u<<FE1; UDR1='F'; USART1_RX_vect(); radio_process_tasks();
    assert(radio_get_current_band()==2 && !radio_is_offline() && !main_flags);
    radio_set_current_band(0); assert(radio_is_offline());
}

static uint8_t power_enabled,power_watts;
void eeprom_get_radio_features(unsigned char *enabled,unsigned char *f,unsigned char *s) { *enabled=power_enabled; *f=0; *s=3; }
unsigned char eeprom_get_band_power(unsigned char b) { return b ? power_watts : 0; }
void eeprom_set_radio_power_enabled(unsigned char v) { power_enabled=v; }
void frequency_display_init(uint8_t f,uint8_t s) { (void)f; (void)s; }
void main_update_status_field(void) {}
static void power_exchange(const char *command,const char *reply)
{
    if(!strcmp(command,"FT;IF;OI;")) {
        const char *queries[]={"FT;","IF;","OI;"};
        unsigned i;
        for(i=0;i<3;++i) {
            char frame[40]; const char *end=strchr(reply,';');
            if(!end) { power_exchange(queries[i],""); break; }
            assert((size_t)(end-reply+1)<sizeof frame);
            memcpy(frame,reply,(size_t)(end-reply+1)); frame[end-reply+1]=0;
            power_exchange(queries[i],frame); reply=end+1;
        }
        return;
    }
    advance(310); drain();
    if(strcmp(pc_wire,command) || radio_size) fprintf(stderr,"Power expected <%s> USB <%s> radio <%s>\n",command,pc_wire,radio_wire);
    assert(!strcmp(pc_wire,command) && !radio_size); clear_wires();
    from_pc(reply); radio_process_tasks(); drain(); assert(!pc_size && !radio_size);
}
static void bcd_power_test(void)
{
    power_enabled=1; power_watts=50; status.selected_rx_antenna=0; status.selected_band=1;
    radio_interface_load_eeprom(); radio_interface_init(); radio_set_current_band(1); clear_wires();
    cat_power_band_changed(1);
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    assert(cat_power_inhibited() && radio_get_current_band()==1);
    power_exchange("PC050;PC;","PC050;"); assert(cat_power_inhibited());
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    assert(cat_power_status()==CAT_POWER_CONFIRMED && !cat_power_inhibited());
    assert(radio_get_frequency_hz()==1850123 && radio_get_cat_frequency()==1850);
    advance(5100); assert(!radio_get_frequency_hz());
    from_pc("IF001001850124+000000200000;"); radio_process_tasks();
    assert(radio_get_frequency_hz()==1850124); /* Passive IF updates refresh the display without selector spam. */
    clear_wires(); advance(110); radio_poll_status(); drain(); clear_wires();
    advance(21000); assert(radio_get_current_band()==1 && !radio_is_offline() && !cat_power_inhibited());
    assert(!radio_get_frequency_hz() && !pc_size && !radio_size);
    /* A wrong readback is retried through the real USB owner/decoder path,
     * with PTT held until fresh context and a matching power readback agree. */
    cat_power_band_changed(1);
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    power_exchange("PC050;PC;","PC025;");
    assert(cat_power_status()==CAT_POWER_FAILED && cat_power_inhibited());
    advance(4999); drain(); assert(!pc_size && !radio_size);
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    power_exchange("PC050;PC;","PC050;"); assert(cat_power_inhibited());
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    assert(cat_power_status()==CAT_POWER_CONFIRMED && !cat_power_inhibited());
    /* Recover from silence too, after USB request ownership expires. */
    cat_power_band_changed(1); power_exchange("FT;IF;OI;","");
    advance(2000); drain(); assert(cat_power_status()==CAT_POWER_FAILED && !pc_size);
    advance(5000); drain(); assert(!strcmp(pc_wire,"FT;") && !radio_size);
    clear_wires(); from_pc("FT0;");
    radio_process_tasks(); drain();
    power_exchange("IF;","IF001001850123+000000200000;");
    power_exchange("OI;","OI001007100000+000000200000;");
    power_exchange("PC050;PC;","PC050;");
    power_exchange("FT;IF;OI;","FT0;IF001001850123+000000200000;OI001007100000+000000200000;");
    assert(cat_power_status()==CAT_POWER_CONFIRMED && !cat_power_inhibited());
    power_enabled=0;
}
static void router_forwarded_test(void)
{
    /* FTDX101 replies observed through Router with autoinformation forwarding:
     * unsolicited selector frames and split serial reads must not hide a poll. */
    radio_interface_load_eeprom(); radio_interface_init(); radio_set_current_band(2);
    clear_wires(); advance(110); assert(!radio_poll_status()); drain();
    assert(!strcmp(pc_wire,"FT;") && !radio_size); clear_wires();
    advance(2000); assert(!radio_get_frequency_hz() && radio_get_current_band()==2);
    assert(!radio_poll_status()); drain(); assert(!strcmp(pc_wire,"FT;")); clear_wires();
    from_pc("VS0;ST0;SY0;FT0;"); radio_process_tasks();
    advance(99); drain(); assert(!pc_size); advance(1); drain(); assert(!strcmp(pc_wire,"IF;")); clear_wires();
    from_pc("IF001021244820+000010200000;"); radio_process_tasks();
    advance(100); drain(); assert(!strcmp(pc_wire,"OI;")); clear_wires();
    advance(76); from_pc("OI001007043"); radio_process_tasks();
    from_pc("040+000010300000;"); radio_process_tasks();
    assert(radio_get_frequency_hz()==21244820ul && radio_get_current_band()==2);
    advance(1000); assert(!radio_poll_status()); drain();
    assert(!strcmp(pc_wire,"FT;") && !radio_size); clear_wires();
    from_pc("VS0;ST0;SY0;FT0;"); radio_process_tasks();
    power_exchange("IF;","IF001021244820+000010200000;");
    power_exchange("OI;","OI001007043040+000010300000;");
    radio_process_tasks(); radio_process_tasks(); drain();
    assert(radio_get_frequency_hz()==21244820ul && radio_get_current_band()==2);
    assert(!pc_size && !radio_size); /* Incoming autoinformation is never echoed. */
}
static void live_preamp_test(void)
{
    unsigned before=preamp_saves;
    struct_radio_settings *r=radio_settings_get_ptr();
    saved_preamp=0; radio_interface_load_eeprom(); radio_interface_init(); radio_set_current_band(2);
    status.selected_rx_antenna=1; clear_wires();
    assert(!radio_interface_get_rx_preamp() && !cat_preamp_active() && radio_interface_rx_preamp_available());
    r->cat_enabled=0; radio_interface_set_rx_preamp(3); assert(preamp_saves==before);
    r->cat_enabled=1; r->radio_model=RADIO_MODEL_KENWOOD;
    radio_interface_set_rx_preamp(3); assert(preamp_saves==before && !radio_interface_rx_preamp_available());
    r->radio_model=RADIO_MODEL_FTDX101; radio_tx_active(); radio_interface_set_rx_preamp(3);
    assert(preamp_saves==before); radio_tx_deactive(); radio_interface_set_rx_preamp(4); assert(preamp_saves==before);
    radio_interface_set_rx_preamp(3); assert(saved_preamp==3 && preamp_saves==before+1);
    radio_interface_set_rx_preamp(3); assert(preamp_saves==before+1);
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA0;","PA01;");
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA02;PA0;","PA02;");
    radio_interface_set_rx_preamp(1);
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA0;","PA02;");
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA00;PA0;","PA00;");
    radio_interface_set_rx_preamp(0); assert(!radio_interface_get_rx_preamp() && cat_preamp_active());
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA0;","PA00;");
    bcd_exchange("FA;","FA001850000;"); bcd_exchange("PA01;PA0;","PA01;");
    assert(!cat_preamp_active() && !saved_preamp);
    radio_interface_load_eeprom(); radio_interface_init(); assert(!radio_interface_get_rx_preamp());
    status.selected_rx_antenna=0; radio_interface_set_rx_preamp(2);
    radio_interface_load_eeprom(); radio_interface_init(); assert(radio_interface_get_rx_preamp()==2);
}

int main(void)
{
    unsigned i;
    start(RADIO_MODEL_KENWOOD,"AI0;"); assert(!strcmp(radio_wire,"IF;"));
    from_radio("IF00001850000;"); assert(radio_get_current_band()==1 && !pc_size); clear_wires();
    for(i=1;i<=20;++i) {
        advance(1000); radio_poll_status(); drain();
        if(i<20) assert(radio_get_current_band()==1 && !main_flags);
    }
    assert(!radio_get_current_band() && !radio_get_current_freq() && (main_flags&(1u<<FLAG_POLL_RADIO)));
    /* One unanswered private IF holds ownership; twenty opportunities do not
     * inject twenty ambiguous reads. The timeout does not reset that ownership. */
    assert(!strcmp(radio_wire,"IF;") && !pc_size);
    from_pc("IF;"); from_radio("IF00001850000;"); assert(!pc_size);
    assert(radio_get_current_band()==1); /* Valid late reply allows recovery. */
    from_radio("IF00001850000;"); assert(!strcmp(pc_wire,"IF00001850000;"));

    start(RADIO_MODEL_KENWOOD,"AI2;"); assert(usart_cat_monitoring() && !radio_size);
    from_radio("IF00001850000;"); clear_wires();
    for(i=0;i<60;++i) { advance(1000); radio_poll_status(); drain(); }
    assert(radio_get_current_band()==1 && !main_flags && !radio_size);
    from_pc("AI0;"); assert(!usart_cat_monitoring()); clear_wires(); advance(100);
    assert(!radio_poll_status()); drain(); advance(20000);
    assert(!radio_get_current_band() && main_flags);

    start(RADIO_MODEL_FTDX101,"AI0;"); assert(!strcmp(radio_wire,"FT;IF;OI;"));
    from_radio("FT0;IF001001850000+000000200000;OI001007100000+000000200000;");
    assert(radio_get_current_freq()==1850 && !pc_size); clear_wires();
    /* Selector-only responses cannot keep a cached frequency alive. */
    for(i=1;i<=20;++i) {
        advance(999); from_radio("FT0;"); advance(1); radio_poll_status(); drain();
        if(i<20) assert(radio_get_current_band()==1 && !main_flags);
    }
    assert(!radio_get_current_band() && main_flags);
    from_radio("FT0;IF001001850000+000000200000;"); assert(radio_get_current_band()==1);

    start(RADIO_MODEL_KENWOOD,"AI0;"); from_radio("IF00001850000;"); clear_wires();
    radio_tx_active(); advance(60000); assert(radio_poll_status()); drain();
    assert(!radio_size && !main_flags && radio_get_current_band()==1);
    radio_interface_set_no_poll_tx(0); assert(!radio_poll_status()); drain(); assert(!strcmp(radio_wire,"IF;"));
    from_radio("IF00001950000;"); assert(radio_get_current_freq()==1950 && !pc_size);
    advance(60000); assert(!main_flags && radio_get_current_band()==1);
    radio_tx_deactive(); advance(19999); assert(radio_get_current_band()==1);
    advance(1); assert(!radio_get_current_band() && main_flags);
    puts("CAT liveness: real UART/decoder, quiet AI monitor, retained late-reply ownership, fresh TX state and TX polling policy passed");
    bcd_preamp_test();
    bcd_power_test();
    router_forwarded_test();
    live_preamp_test();
    puts("BCD + USB CAT: band retained, polling during transactions, preamp restore, power recovery, CAT-loss isolation and Router forwarded replies passed");
    return 0;
}
