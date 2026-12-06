#include <avr/io.h>
#include "front_panel/usart.h"
#include "front_panel/cat_stream.h"
#include "front_panel/cat_preamp.h"
#include "front_panel/radio_interface.h"
#include "band_plan.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint8_t UCSR0A,UCSR0B,UCSR0C,UBRR0H,UBRR0L;
uint8_t UCSR1A,UCSR1B,UCSR1C,UDR1,UBRR1H,UBRR1L;
uint8_t UCSR3A,UCSR3B,UCSR3C,UDR3,UBRR3H,UBRR3L;
void USART1_RX_vect(void); void USART3_RX_vect(void);
void USART1_UDRE_vect(void); void USART3_UDRE_vect(void);
static cat_stream decoder;
static uint32_t now;
static uint8_t wanted,ptt,hint;
static char radio_wire[256],pc_wire[256];
static unsigned radio_size,pc_size;
unsigned char radio_freq_to_band(unsigned int f)
{ return f>=3500 && f<=4000 ? BAND_80M : f>=14000 && f<=14350 ? BAND_20M : f>=28000 && f<=29700 ? BAND_10M : 0; }
static void drain(void)
{
    uint8_t byte,r;
    uint16_t frequency;
    while(UCSR1B&(1u<<UDRIE1)) { USART1_UDRE_vect(); assert(pc_size+1<sizeof pc_wire); pc_wire[pc_size++]=(char)UDR1; }
    while(UCSR3B&(1u<<UDRIE3)) { USART3_UDRE_vect(); assert(radio_size+1<sizeof radio_wire); radio_wire[radio_size++]=(char)UDR3; }
    pc_wire[pc_size]=radio_wire[radio_size]=0;
    UCSR1A=1u<<TXC1; UCSR3A=1u<<TXC3;
    while((r=usart_receive(&byte))) {
        assert(r==1);
        cat_stream_byte(&decoder,byte,now,&frequency);
        if(decoder.frame_length) cat_preamp_frame(decoder.prefix,decoder.frame_length,now);
    }
}
static void tick(unsigned ms)
{ while(ms--) { ++now; usart_1ms_tick(); cat_preamp_poll(wanted,hint,ptt,now); drain(); } }
static void from_radio(const char *p)
{ while(*p) { UCSR3A=0; UDR3=(uint8_t)*p++; USART3_RX_vect(); drain(); } }
static void from_pc(const char *p)
{ while(*p) { UCSR1A=0; UDR1=(uint8_t)*p++; USART1_RX_vect(); drain(); } }
static void clear(void) { pc_size=radio_size=0; pc_wire[0]=radio_wire[0]=0; }
static void request(const char *command,const char *reply)
{
    tick(110);
    if(strcmp(radio_wire,command)) fprintf(stderr,"expected <%s>, got <%s>\n",command,radio_wire);
    assert(!strcmp(radio_wire,command)); clear();
    if(reply) from_radio(reply);
}
static void start(uint8_t model,uint8_t mode,uint8_t band)
{
    wanted=ptt=0; hint=band; now=0;
    usart_set_cat_mode(1,model); usart1_init(95,1); usart3_init(95,1);
    cat_stream_init(&decoder,model,0); cat_preamp_init(model,mode); clear(); tick(110); clear();
}
static void yaesu_enable(void)
{
    wanted=1; request("AI;","AI0;"); request("FA;","FA003600000;");
    request("PA0;","PA01;"); request("FA;","FA003600000;");
    request("PA02;PA0;","PA02;"); assert(!cat_preamp_busy()); clear();
}
static void live_choice_test(void)
{
    start(RADIO_MODEL_FTDX101,0,BAND_80M); wanted=1;
    cat_preamp_set_mode(3); yaesu_enable();
    cat_preamp_set_mode(3); cat_preamp_set_mode(4); tick(3000); assert(!radio_size);
    cat_preamp_set_mode(1);
    request("FA;","FA003600000;"); request("PA0;","PA02;");
    request("FA;","FA003600000;"); request("PA00;PA0;","PA00;");
    cat_preamp_set_mode(3);
    request("FA;","FA003600000;"); request("PA0;","PA00;");
    request("FA;","FA003600000;"); request("PA02;PA0;","PA02;");
    cat_preamp_set_mode(0); ptt=1; tick(10000); assert(!radio_size);
    ptt=0; request("FA;","FA003600000;"); request("PA0;","PA02;");
    request("FA;","FA003600000;"); request("PA01;PA0;","PA01;");
    assert(!cat_preamp_busy() && !cat_preamp_active());
    tick(10000); assert(!radio_size); /* Original AMP 1 survives all menu changes. */

    /* A delayed reply to a write accepted before Disabled must not throw away
     * the original or reapply the override after its restoration. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;","PA01;");
    request("FA;","FA003600000;"); request("PA02;PA0;",0);
    cat_preamp_set_mode(0); tick(1); from_radio("PA02;");
    request("FA;","FA003600000;"); request("PA0;","PA02;");
    request("FA;","FA003600000;"); request("PA01;PA0;","PA01;");
    assert(!cat_preamp_active());

    /* A choice made while an old read times out is serviced once that private
     * reply drains; it never replaces the saved original with an override. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;",0);
    cat_preamp_set_mode(1); tick(2200); assert(!radio_size); from_radio("PA01;");
    request("FA;","FA003600000;"); request("PA0;","PA01;");
    request("FA;","FA003600000;"); request("PA00;PA0;","PA00;");
    cat_preamp_set_mode(0); hint=BAND_20M; tick(1000); assert(!radio_size && cat_preamp_active());
    hint=BAND_80M;
    request("FA;","FA003600000;"); request("PA0;","PA00;");
    request("FA;","FA003600000;"); request("PA01;PA0;","PA01;");
    assert(!cat_preamp_active()); /* Disabled still restores saved bands on return. */

    start(RADIO_MODEL_ELECRAFT_K3,2,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA00003600000;"); request("AR;","AR1;");
    request("PA;","PA0;"); request("FA;","FA00003600000;"); request("AR;","AR1;");
    request("PA1;PA;","PA1;"); cat_preamp_set_mode(0);
    request("FA;","FA00003600000;"); request("AR;","AR1;"); request("PA;","PA1;");
    request("FA;","FA00003600000;"); request("AR;","AR1;"); request("PA0;PA;","PA0;");
    assert(!cat_preamp_active());
}
int main(void)
{
    unsigned i;
    start(RADIO_MODEL_FTDX101,3,BAND_80M); yaesu_enable();
    tick(5000); assert(!radio_size); /* Other RX selections keep the same snapshot. */
    wanted=0; ptt=1; tick(10000); assert(!radio_size);
    ptt=0; request("FA;","FA003600000;"); request("PA0;","PA02;");
    request("FA;","FA003600000;"); request("PA01;PA0;","PA01;");
    clear(); tick(5000); assert(!radio_size && !cat_preamp_busy());

    /* A restore must never apply an 80m value to 20m. Keep it until MAIN
     * returns to the original band, irrespective of the selected TX VFO. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); yaesu_enable();
    wanted=0; hint=BAND_20M; tick(1000); assert(!radio_size);
    hint=BAND_80M; request("FA;","FA003600000;"); request("PA0;","PA02;");
    request("FA;","FA003600000;"); request("PA01;PA0;","PA01;");

    /* No command that addresses SUB, and MAIN private reads cannot consume a
     * SUB response or the logger's later response to its own MAIN read. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;",0);
    from_pc("PA0;"); assert(!strcmp(radio_wire,"PA0;")); clear();
    from_radio("PA12;PA01;PA01;"); assert(!strcmp(pc_wire,"PA12;PA01;")); clear();
    request("FA;","FA003600000;"); request("PA02;PA0;","PA02;");

    for(i=0;i<2;++i) {
        start(RADIO_MODEL_ELECRAFT_K3,3,i ? BAND_10M : BAND_80M); wanted=1;
        request("AI;","AI0;"); request("FA;",i ? "FA00028500000;" : "FA00003600000;");
        request("AR;","AR0;"); request("PA;","PA0;");
        if(i) request("OM;","OM APXSDFfLVR--;");
        request("FA;",i ? "FA00028500000;" : "FA00003600000;"); request("AR;","AR0;");
        request(i ? "PA2;PA;" : "PA1;PA;",i ? "PA2;" : "PA1;"); clear();
        wanted=0; cat_preamp_release(now);
        request("FA;",i ? "FA00028500000;" : "FA00003600000;");
        request("AR;","AR0;"); request("PA;",i ? "PA2;" : "PA1;");
        request("FA;",i ? "FA00028500000;" : "FA00003600000;"); request("AR;","AR0;");
        request("PA0;PA;","PA0;"); assert(!cat_preamp_busy());
    }
    start(RADIO_MODEL_ELECRAFT_K3,3,BAND_10M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA00028500000;"); request("AR;","AR1;");
    request("PA;","PA0;"); request("OM;","OM -P-S--------;");
    request("FA;","FA00028500000;"); request("AR;","AR1;"); request("PA1;PA;","PA1;");

    /* Read timeout never guesses the original, leaks a late private reply,
     * or keeps issuing retries. Rapid enable/disable never applies a stale ON. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;",0);
    tick(5000); assert(!radio_size && !cat_preamp_busy()); from_radio("PA01;");
    assert(!pc_size); tick(1000); assert(!radio_size);
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;",0);
    wanted=0; tick(1); from_radio("PA01;"); tick(5000);
    assert(!strstr(radio_wire,"PA02;") && !strstr(radio_wire,"PA00;"));

    /* AI state is preserved. Its asynchronous updates remain visible. */
    start(RADIO_MODEL_FTDX101,1,BAND_80M); wanted=1;
    request("AI;","AI1;"); request("FA;","FA003600000;");
    request("PA0;","PA01;"); assert(!strcmp(pc_wire,"PA01;")); clear();
    request("FA;","FA003600000;"); request("PA00;PA0;","PA00;");
    assert(!strcmp(pc_wire,"PA00;"));
    /* USB uses the same preamp state machine, without a logger forwarding
     * direction or an AI discovery dependency. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); usart_set_cat_usb(1); wanted=1;
    tick(110); assert(!strcmp(pc_wire,"FA;") && !radio_size); clear();
    from_pc("FA003600000;"); tick(110); assert(!strcmp(pc_wire,"PA0;") && !radio_size); clear();
    from_pc("PA01;"); tick(110); assert(!strcmp(pc_wire,"FA;")); clear();
    from_pc("FA003600000;"); tick(110); assert(!strcmp(pc_wire,"PA02;PA0;")); clear();
    from_pc("PA02;"); assert(!cat_preamp_busy() && !pc_size && !radio_size);
    wanted=0; tick(110); assert(!strcmp(pc_wire,"FA;")); clear();
    from_pc("FA003600000;"); tick(110); assert(!strcmp(pc_wire,"PA0;")); clear();
    from_pc("PA02;"); tick(110); assert(!strcmp(pc_wire,"FA;")); clear();
    from_pc("FA003600000;"); tick(110); assert(!strcmp(pc_wire,"PA01;PA0;")); clear();
    from_pc("PA01;"); assert(!cat_preamp_busy() && !pc_size && !radio_size);
    /* Even an already-matching preamp has a remembered original. */
    start(RADIO_MODEL_FTDX101,3,BAND_80M); wanted=1;
    request("AI;","AI0;"); request("FA;","FA003600000;"); request("PA0;","PA02;");
    assert(!cat_preamp_busy()); wanted=0;
    request("FA;","FA003600000;"); request("PA0;","PA01;");
    request("FA;","FA003600000;"); request("PA02;PA0;","PA02;");
    start(RADIO_MODEL_FTDX101,0,BAND_80M); wanted=1; tick(10000); assert(!radio_size);
    start(RADIO_MODEL_KENWOOD,3,BAND_80M); wanted=1; tick(10000); assert(!radio_size);
    live_choice_test();
    puts("CAT preamp: live choices, retained originals, MAIN-only restore, K3 capability fallback, band/path ownership, PTT deferral, timeouts, logger replies and AI passed");
    return 0;
}
