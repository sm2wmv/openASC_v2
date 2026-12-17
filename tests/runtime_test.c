#include "front_panel/runtime.h"
#include "front_panel/main.h"
#include "front_panel/radio_interface.h"
#include "front_panel/display_handler.h"
#include "front_panel/led_control.h"
#include "event_queue.h"
#include <assert.h>
#include <stdio.h>
struct_status status;
struct_runtime_settings runtime_settings;
unsigned int main_flags;
uint8_t OCR0A=229;
static uint8_t setup,sleeping,transmitting,interval=10;
static uint8_t allow_tx_poll;
static uint8_t radio_interface=RADIO_INTERFACE_MANUAL;
static unsigned enables,serial_ticks,ping_ticks,led_updates;
unsigned char computer_interface_is_active(void) { return setup; }
unsigned char display_handler_screensaver_mode(void) { return sleeping; }
void display_handler_enable_screensaver(void) { sleeping=1; ++enables; }
void display_handler_set_backlight(unsigned char level) { assert(level==DISPLAY_SCREENSAVER_DEF_CONTRAST); }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char radio_poll_allowed(void) { return !transmitting || allow_tx_poll; }
unsigned char radio_interface_get_poll_interval(void) { return interval; }
unsigned char radio_interface_get_interface(void) { return radio_interface; }
unsigned char antenna_ctrl_get_rotatable(void) { return 5; }
void led_set_tx_ant(unsigned char index,enum enum_led_state value) { assert(index==1 || index==3); assert(value<=LED_STATE_OFF); ++led_updates; }
void bus_ping_advance(uint16_t ticks) { ping_ticks+=ticks; }
void internal_comm_1ms_timer(void) { ++serial_ticks; }
void usart_1ms_tick(void) {}
void TIMER0_COMPA_vect(void);
int main(void)
{
    uint32_t cycles=0;
    unsigned i;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    event_queue_init();
    for(i=0;i<1000;++i) { cycles+=OCR0A+1u; TIMER0_COMPA_vect(); }
    assert(cycles==230400 && serial_ticks==1000);
    front_runtime_poll(); assert(event_queue_time()==1000 && ping_ticks==10);
    assert(runtime.display_due && (main_flags&(1u<<FLAG_POLL_RADIO)));
    assert(runtime.counter_screensaver_timeout==1 && runtime.counter_critical_cmd_check==255);
    main_flags=(1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_CHANGE_SUBMENU);
    front_runtime_advance(UINT16_MAX);
    assert(runtime.counter_last_pulse_event==UINT16_MAX && runtime.counter_ping_interval==UINT16_MAX);
    assert(runtime.counter_powermeter_update_text==UINT16_MAX);
    assert(main_flags&(1u<<FLAG_PROCESS_RX_ANT_CHANGE));
    assert(main_flags&(1u<<FLAG_PROCESS_SUBMENU_CHANGE));
    status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE;
    for(i=0;i<100;++i) front_runtime_advance(UINT16_MAX);
    assert(!runtime.counter_screensaver_timeout && !enables);
    status.function_status=0;
    for(i=0;i<DISPLAY_SCREENSAVER_TIMEOUT;++i) front_runtime_advance(1000);
    assert(enables==1);
    front_runtime_advance(UINT16_MAX); assert(enables==1);
    main_flags=0; transmitting=1; front_runtime_advance(1000); assert(!(main_flags&(1u<<FLAG_POLL_RADIO)));
    allow_tx_poll=1; front_runtime_advance(1000); assert(main_flags&(1u<<FLAG_POLL_RADIO));
    allow_tx_poll=0; main_flags=0; front_runtime_advance(1000); assert(!(main_flags&(1u<<FLAG_POLL_RADIO)));
    transmitting=0; interval=0; runtime.counter_poll_radio=0; main_flags=0;
    front_runtime_advance(999); assert(!(main_flags&(1u<<FLAG_POLL_RADIO)));
    front_runtime_advance(1); assert(main_flags&(1u<<FLAG_POLL_RADIO));
    {
        const uint16_t elapsed[]={1,1,7,10,49,1000,65535,65535,1};
        unsigned j;
        /* Period boundaries, batched catch-up and changing to a shorter radio
         * interval must agree with elapsed time, not the number of polls. */
        for(i=1;i<=255;++i) {
            uint32_t radio_phase=2549; interval=(uint8_t)i; runtime.counter_poll_radio=(uint16_t)radio_phase;
            for(j=0;j<sizeof elapsed/sizeof elapsed[0];++j) {
                uint32_t before=event_queue_time(),total=radio_phase+elapsed[j];
                unsigned period=i*10u;
                main_flags=0; runtime.display_due=0;
                front_runtime_advance(elapsed[j]);
                assert(runtime.counter_poll_radio==total%period);
                assert(!!(main_flags&(1u<<FLAG_POLL_RADIO))==(total>=period));
                assert(!!runtime.display_due==(event_queue_time()/10u!=before/10u));
                assert(ping_ticks==event_queue_time()/100u);
                radio_phase=total%period;
            }
        }
    }
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL; interval=100;
    for(i=0;i<=RADIO_INTERFACE_BCD;++i) {
        radio_interface=(uint8_t)i; runtime.counter_poll_radio=0; main_flags=0;
        front_runtime_advance(1000);
        assert(!!(main_flags&(1u<<FLAG_POLL_RADIO))==(i==RADIO_INTERFACE_BCD || i==RADIO_INTERFACE_CAT_POLL));
    }
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    status.function_status=(1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE);
    status.knob_function=KNOB_FUNCTION_RX_ANT; front_runtime_advance(500); assert(!led_updates);
    status.knob_function=KNOB_FUNCTION_SET_HEADING; front_runtime_advance(500); assert(led_updates==2);
    status.knob_function=KNOB_FUNCTION_SET_SUBMENU; front_runtime_advance(500); assert(led_updates==2);
    setup=1; main_flags=0;
    i=ping_ticks; runtime.counter_ping_interval=0;
    front_runtime_advance(UINT16_MAX); assert(main_flags==(1u<<FLAG_POLL_EXT_DEVICES));
    assert(ping_ticks>=i+655 && runtime.counter_ping_interval==UINT16_MAX);
    puts("Runtime: exact application clock average, bounded catch-up, saturation, menu/sleep ownership, CAT interval and setup passed");
    return 0;
}
