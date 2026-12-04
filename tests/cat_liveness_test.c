/* Exercise real UART ownership, CAT decoding and the foreground watchdog. */
#include <avr/io.h>
#include "front_panel/radio_interface.h"
#include "front_panel/usart.h"
#include "front_panel/main.h"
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
uint32_t event_queue_time(void) { return now; }
void main_update_ptt_status(void) {}
void main_update_critical_list(void) {}
unsigned char main_get_powermeter_address(unsigned char band) { (void)band; return 0; }
void display_handler_repaint(void) {}
void display_handler_new_view_powermeter(void) {}
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *data)
{ (void)c; (void)n; (void)data; return 1; }
void eeprom_get_radio_settings_structure(struct_radio_settings *p) { memset(p,0,sizeof *p); }
unsigned char eeprom_get_radio_poll_policy(void) { return 1; }
unsigned int band_ctrl_get_low_portion_low(unsigned char band) { return band==1 ? 1800 : 0; }
unsigned int band_ctrl_get_low_portion_high(unsigned char band) { return band==1 ? 1900 : 0; }
unsigned int band_ctrl_get_high_portion_low(unsigned char band) { return band==1 ? 1900 : 0; }
unsigned int band_ctrl_get_high_portion_high(unsigned char band) { return band==1 ? 2000 : 0; }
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
    return 0;
}
