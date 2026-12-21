#include "front_panel/amplifier_presets.h"
static unsigned char active_segments=2;
unsigned char band_ctrl_segment_count(void) { return active_segments; }
#include "front_panel/event_handler.h"
#include "front_panel/main.h"
#include "front_panel/runtime.h"
#include "front_panel/board.h"
#include "front_panel/led_control.h"
#include "front_panel/menu.h"
#include "front_panel/display_handler.h"
#include "front_panel/rotary_encoder.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
static struct_setting settings;
struct_setting *main_get_settings_ptr(void) { return &settings; }
unsigned char main_get_amp_func_flags(void) { return settings.amp_func_conf; }
static unsigned recalls;
static uint8_t recalled_segment;
static unsigned mode_requests;
void amplifier_mode_requested(uint8_t sequence) { assert(sequence==0x7e); ++mode_requests; }
void amplifier_presets_manual_recall(uint8_t segment) { ++recalls; recalled_segment=segment; }
struct_runtime_settings runtime_settings;
front_runtime_state runtime;
unsigned int main_flags;
static uint16_t buttons;
uint8_t PINE,EICRB,EIFR,EIMSK;
void INT6_vect(void);
void INT7_vect(void);
static void encoder_phase(uint8_t value)
{
    uint8_t changed=(PINE>>6)^value;
    PINE=value<<6;
    if(changed&1u) INT6_vect();
    if(changed&2u) INT7_vect();
}
static void encoder_cycle(uint8_t up)
{ encoder_phase(up ? 1 : 2); encoder_phase(0); encoder_phase(up ? 2 : 1); encoder_phase(3); }
static uint8_t capture_during_menu;
static unsigned last_heading;
static uint32_t now;
static unsigned setup_requests;
static uint8_t setup;
uint32_t event_queue_time(void) { return now; }
unsigned char computer_interface_is_active(void) { return setup; }
void setup_request(void) { ++setup_requests; status.function_status|=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS; }
static uint8_t transmitting,rotatable=4,last_rotator,aux=EXT_CTRL_ROTATE_CW,sub_position;
static unsigned keys,tx1,tx2,rx4,txrx,stops,critical,menu_actions,rotations,amp_messages,rx_toggles,views;
static uint8_t last_data[4],amp_queue_full;
static uint8_t rotator_base=30,stop_address,stop_sub,accept_rotation=1,accept_stop=1;
unsigned char ext_key_get_assignment(unsigned char index) { assert(index<21); ++keys; return 0; }
uint8_t bus_get_address(void) { return 1; }
unsigned char main_get_amp_addr(void) { return 2; }
unsigned char main_get_amp_ctrl_enabled(void) { return 1; }
unsigned char main_get_amp_sub_addr(void) { return 3; }
static unsigned char active_band=5,last_segment;
unsigned char main_get_current_band(void) { return active_band; }
bus_result bus_add_tx_message_tracked(uint8_t f,uint8_t t,uint8_t flags,uint8_t c,uint8_t n,
                                      const uint8_t *d,uint8_t *sequence)
{
    assert(f==1 && t==2 && flags==WMV_ACK_REQUEST && d[0]==3);
    assert(c==BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS && n==1 && sequence);
    *sequence=amp_queue_full ? 0 : 0x7e;
    return amp_queue_full ? WMV_FULL : WMV_OK;
}
bus_result bus_add_tx_message(uint8_t f,uint8_t t,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *d)
{
    assert(f==1 && t==2 && flags==1 && d[0]==3);
    assert(c==BUS_CMD_AMPLIFIER_TUNE && n==4);
    if(amp_queue_full) return WMV_FULL;
    ++amp_messages; memcpy(last_data,d,4); return WMV_OK;
}
void clear_screensaver_timer(void) {}
void display_handler_repaint(void) {}
void display_handler_prev_view(void) {}
void display_handler_new_view(unsigned int view) { (void)view; ++views; }
void main_update_critical_list(void) { ++critical; }
unsigned char main_set_new_band(unsigned char band) { assert(band<=BAND_MAX); if(transmitting) return 0; status.selected_band=band; return 1; }
void set_knob_function(unsigned char function) { status.knob_function=function; }
void set_tx_ant_leds(void) {}
unsigned char main_get_aux_button(unsigned char index) { assert(index==1 || index==2); return aux; }
void event_set_rx_antenna(unsigned char ant) { assert(ant<=12); }
void event_tx_button1_pressed(void) { ++tx1; }
void event_tx_button2_pressed(void) { ++tx2; }
void event_tx_button3_pressed(void) {}
void event_tx_button4_pressed(void) {}
void event_rx_button1_pressed(void) {}
void event_rx_button2_pressed(void) {}
void event_rx_button3_pressed(void) {}
void event_rx_button4_pressed(void) { ++rx4; }
void event_txrx_mode_pressed(void) { ++txrx; }
void event_rxant_button_pressed(void) { ++rx_toggles; }
void antenna_ctrl_rotate_cw(void) { ++rotations; }
void antenna_ctrl_rotate_ccw(void) { ++rotations; }
void antenna_ctrl_rotate_stop(void) { ++stops; }
unsigned char antenna_ctrl_rotate(unsigned char index,unsigned int heading) { assert(index<4 && heading>=300 && heading<=660); if(!accept_rotation) return 0; last_heading=heading; ++rotations; return 1; }
unsigned char antenna_ctrl_get_antenna_to_rotate(void) { return last_rotator; }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char index) { return index<4 ? rotator_base+index : 0; }
unsigned char antenna_ctrl_get_rotator_sub_addr(unsigned char index) { return index<4 ? 4+index : 0; }
unsigned char antenna_ctrl_rotate_stop_target(unsigned char address,unsigned char sub_address)
{ if(!accept_stop) return 0; stop_address=address; stop_sub=sub_address; ++stops; return 1; }
unsigned char antenna_ctrl_get_rotatable(void) { return rotatable; }
void antenna_ctrl_set_antenna_to_rotate(unsigned char index) { assert(index==2); last_rotator=index; }
unsigned int antenna_ctrl_get_direction(unsigned char index) { assert(index==2); return 500; }
unsigned int antenna_ctrl_get_start_heading(unsigned char index) { assert(index==2); return 300; }
unsigned int antenna_ctrl_get_max_rotation(unsigned char index) { assert(index==2); return 360; }
unsigned char antenna_ctrl_next_rx(unsigned char current,unsigned char up) { (void)current; return up ? 12 : 2; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char radio_interface_get_interface(void) { return 0; }
void band_ctrl_change_band_portion(unsigned char portion) { assert(portion>=1 && portion<=active_segments); last_segment=portion; }
static unsigned char override_requested;
void band_ctrl_select_segment(unsigned char portion,unsigned char override_cat) {
    if(!status.selected_band || transmitting || !portion || portion>active_segments) return;
    override_requested=override_cat;
    status.current_band_portion=status.new_band_portion=portion; band_ctrl_change_band_portion(portion);
}
void sub_menu_set_array_dir(unsigned char pos) { assert(pos<8); }
void sub_menu_set_stack_comb(unsigned char pos) { assert(pos<6); }
void sub_menu_pos_up(unsigned char index) { assert(index<4); if(index==2) sub_position=(sub_position+1u)%4; }
void sub_menu_pos_down(unsigned char index) { assert(index<4); if(index==2) sub_position=sub_position ? sub_position-1u : 3; }
unsigned char sub_menu_get_current_pos(unsigned char index) { assert(index<4); return sub_position; }
unsigned char sub_menu_get_count(void) { return 1; }
unsigned char sub_menu_get_combination_count(unsigned char index) { return index==2 ? 4 : 0; }
unsigned int led_get_status(void) { return 0; }
#define LED_MOCK(name) void name(enum enum_led_state state) { assert(state<=LED_STATE_OFF); }
LED_MOCK(led_set_rotate) LED_MOCK(led_set_submenu) LED_MOCK(led_set_menu)
void menu_reset(void) {}
void menu_set_pos(unsigned char pos) { (void)pos; }
void menu_action(unsigned char action) { assert(action<=MENU_BUTTON_PRESSED); ++menu_actions; if(capture_during_menu) encoder_cycle(1); }
int ih_poll_buttons(void) { return buttons; }
unsigned char ih_poll_ext_devices(void) { return 0; }
void event_parse_ext_event(unsigned int change) { (void)change; }
static void sample(uint16_t value,unsigned n) { buttons=value; while(n--) { now+=10; event_poll_buttons(); } }

static unsigned segment_previous,segment_next;
void band_ctrl_step_segment(unsigned char next) { if(next) ++segment_next; else ++segment_previous; }

int main(void)
{
    unsigned i;
    status.selected_band=1;
    PINE=3u<<6; rotary_encoder_init();
    for(i=0;i<256;++i) event_handler_process_ps2(i);
    assert(keys==21);
    event_process_task(EXT_CTRL_TOGGLE_RX_ANT4); event_process_task(EXT_CTRL_TOGGLE_TXRX_MODE);
    assert(rx4==1 && txrx==1);
    event_process_task(EXT_CTRL_SEGMENT_PREVIOUS); event_process_task(EXT_CTRL_SEGMENT_NEXT);
    assert(segment_previous==1 && segment_next==1);
    status.selected_ant=3;
    settings.amp_band_seg_count=3;
    event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_4);
    event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6);
    assert(!amp_messages && !recalls);
    amp_queue_full=1; event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_3);
    assert(!amp_messages && !recalls);
    amp_queue_full=0; event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_3);
    assert(amp_messages==1 && recalls==1 && recalled_segment==2 && last_data[2]==2);
    assert(last_data[3]==1 && status.selected_ant==3);
    settings.amp_func_conf=1u<<AMP_ANTENNA_PRESETS_ENABLED;
    settings.amp_band_seg_count=6; event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6);
    assert(last_data[0]==3 && last_data[1]==5 && last_data[2]==5 && last_data[3]==3);
    assert(amp_messages==2 && recalls==2 && recalled_segment==5);
    event_process_task(EXT_CTRL_AMPLIFIER_TUNE); assert(amp_messages==2);
    active_band=BAND_6M; event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1);
    active_band=BAND_60M; event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6);
    assert(amp_messages==2 && recalls==2); active_band=5;
    amp_queue_full=1; event_process_task(EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY);
    assert(!mode_requests);
    amp_queue_full=0; event_process_task(EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY);
    assert(mode_requests==1);
    transmitting=1; event_process_task(EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY);
    assert(mode_requests==1); transmitting=0;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
    for(active_segments=1;active_segments<=5;++active_segments) {
        status.current_band_portion=1; last_segment=0;
        for(i=1;i<=active_segments;++i) {
            event_process_task(EXT_CTRL_SEL_BAND_PORTION);
            assert(last_segment==(i==active_segments ? 1 : i+1) && !override_requested);
        }
        transmitting=1; event_process_task(EXT_CTRL_SEL_BAND_PORTION);
        assert(last_segment==1 && status.current_band_portion==1); transmitting=0;
    }
    active_segments=5;
    for(i=1;i<=active_segments;++i) {
        event_process_task(EXT_CTRL_SELECT_SEGMENT_1+i-1u);
        assert(last_segment==i && override_requested);
    }
    active_segments=2;
    event_process_task(EXT_CTRL_TOGGLE_ROTATE_BUTTON);
    assert(status.antenna_to_rotate==3 && last_rotator==2 && status.new_beamheading==500);
    status.rotator_step_resolution=5;
    event_pulse_sensor_up(); assert(status.new_beamheading==505);
    status.new_beamheading=660; event_pulse_sensor_up(); assert(status.new_beamheading==300);
    event_pulse_sensor_down(); assert(status.new_beamheading==660);
    status.new_beamheading=302; event_pulse_sensor_down(); assert(status.new_beamheading==660);
    status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE;
    event_pulse_sensor_up(); event_pulse_button_pressed(); assert(status.new_beamheading==660 && menu_actions==2 && !rotations);
    status.function_status&=~(1u<<FUNC_STATUS_MENU_ACTIVE);
    event_rotate_button_pressed(); assert(!status.antenna_to_rotate);
    rotatable=5; event_rotate_button_pressed(); assert(status.function_status&(1u<<FUNC_STATUS_SELECT_ANT_ROTATE));
    status.function_status=1u<<FUNC_STATUS_RXANT; status.knob_function=KNOB_FUNCTION_RX_ANT;
    main_flags=1u<<FLAG_PROCESS_RX_ANT_CHANGE; runtime.counter_last_pulse_event=1000;
    event_pulse_sensor_up(); assert(status.selected_rx_antenna==12 && !runtime.counter_last_pulse_event && critical);
    assert(!(main_flags&(1u<<FLAG_PROCESS_RX_ANT_CHANGE)) && (main_flags&(1u<<FLAG_CHANGE_RX_ANT)));
    {
        unsigned previous=critical;
        runtime.counter_last_pulse_event=200;
        event_pulse_sensor_up(); /* Already at the only result in this direction. */
        assert(critical==previous && runtime.counter_last_pulse_event==200);
        status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE;
        event_pulse_sensor_up(); assert(runtime.counter_last_pulse_event==200);
        status.function_status&=~(1u<<FUNC_STATUS_MENU_ACTIVE);
        transmitting=1; event_pulse_sensor_down();
        assert(status.selected_rx_antenna==2 && !runtime.counter_last_pulse_event && critical==previous+1);
        transmitting=0; previous=critical;
        status.function_status=1u<<FUNC_STATUS_SUBMENU; status.knob_function=KNOB_FUNCTION_SET_SUBMENU;
        status.sub_menu_antenna_index=2; event_pulse_sensor_up();
        assert(sub_position==1 && !runtime.counter_last_pulse_event && critical==previous+1);
        runtime.counter_last_pulse_event=200; status.sub_menu_antenna_index=0;
        event_pulse_sensor_up(); assert(runtime.counter_last_pulse_event==200 && critical==previous+1);
        status.knob_function=KNOB_FUNCTION_SELECT_BAND; status.new_band=5;
        event_pulse_sensor_down(); assert(status.new_band==6 && runtime.counter_last_pulse_event==200);
        status.knob_function=KNOB_FUNCTION_SET_HEADING; status.antenna_to_rotate=3; status.new_beamheading=500;
        event_pulse_sensor_up(); assert(status.new_beamheading==505 && runtime.counter_last_pulse_event==200);
        status.function_status=0;
    }
    /* A bouncing first button cannot prevent the second being accepted. */
    sample(1,1); sample(2,1); sample(3,1); sample(2,1); sample(3,1);
    assert(tx1==0 && tx2==1);
    sample(3,3); assert(tx1==1 && tx2==1);
    sample(0,4); sample(1,4); assert(tx1==2);
    sample(0,4); sample(1u<<FLAG_BUTTON_AUX1_BIT,4); assert(rotations==1);
    /* A band, selection and assignment change while held must not retarget stop. */
    last_rotator=0; rotator_base=60; aux=EXT_CTRL_TOGGLE_RX_ANT4;
    sample(0,4); assert(stops==1 && stop_address==32 && stop_sub==6);
    event_aux1_button_released(); assert(stops==1);
    aux=EXT_CTRL_ROTATE_CCW;
    event_aux2_button_pressed(); last_rotator=1;
    accept_stop=0; event_aux2_button_released(); assert(stops==1);
    event_aux2_button_pressed(); /* A new press must not overwrite the retained stop. */
    accept_stop=1; event_poll_aux_releases(); assert(stops==2 && stop_address==60 && stop_sub==4);
    event_poll_aux_releases(); assert(stops==2);
    status.function_status=1u<<FUNC_STATUS_ROTATE; status.knob_function=KNOB_FUNCTION_SET_HEADING;
    status.antenna_to_rotate=3; status.new_beamheading=500; accept_rotation=0;
    event_pulse_button_pressed(); assert(status.antenna_to_rotate==3 && (status.function_status&(1u<<FUNC_STATUS_ROTATE)));
    accept_rotation=1; event_pulse_button_pressed(); assert(!status.antenna_to_rotate && !(status.function_status&(1u<<FUNC_STATUS_ROTATE)));
    status.function_status=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
    event_process_task(EXT_CTRL_TOGGLE_RX_ANT4); assert(rx4==1);
    i=stops; event_process_task(EXT_CTRL_ROTATE_STOP); assert(stops==i+1);
    status.function_status=0; setup=1;
    event_process_task(EXT_CTRL_TOGGLE_RX_ANT4); assert(rx4==1);
    setup=0;
    {
        unsigned previous;
        /* A fast turn/reversal queued during a slow peripheral operation must
         * finish in one input pass, with no trailing movement after release. */
        status.function_status=1u<<FUNC_STATUS_ROTATE;
        status.knob_function=KNOB_FUNCTION_SET_HEADING;
        status.antenna_to_rotate=3; status.new_beamheading=500;
        main_flags=0;
        for(i=0;i<15;++i) encoder_cycle(1);
        encoder_cycle(0); assert(rotary_encoder_pending()==32);
        previous=rotations; event_poll_inputs();
        assert(status.new_beamheading==640 && !rotary_encoder_pending() && rotations==previous);
        for(i=0;i<40;++i) event_poll_inputs();
        assert(status.new_beamheading==640);

        /* Clamping at the band-list boundary makes direction order observable.
         * Replacing the FIFO with a signed net count would incorrectly give 0. */
        status.function_status=0; status.knob_function=KNOB_FUNCTION_SELECT_BAND; status.new_band=0;
        encoder_cycle(1); encoder_cycle(0); event_poll_inputs(); assert(status.new_band==2);

        /* Simulate more IRQ captures while a batch is being processed. They
         * remain queued for the next pass instead of extending this one. */
        status.function_status=1u<<FUNC_STATUS_MENU_ACTIVE;
        encoder_cycle(1); previous=menu_actions; capture_during_menu=1;
        event_poll_inputs(); capture_during_menu=0;
        assert(menu_actions==previous+2 && rotary_encoder_pending()==4);
        event_poll_inputs(); assert(menu_actions==previous+6 && !rotary_encoder_pending());

        /* Debounce a confirm press, then capture movement immediately before
         * its accepting sample. The rotation command must use the final value. */
        status.function_status=1u<<FUNC_STATUS_ROTATE;
        status.knob_function=KNOB_FUNCTION_SET_HEADING;
        status.antenna_to_rotate=3; status.new_beamheading=500;
        sample(0,4); sample(1u<<FLAG_BUTTON_PULSE_BIT,3);
        for(i=0;i<3;++i) encoder_cycle(1);
        main_flags|=1u<<FLAG_POLL_BUTTONS; previous=rotations;
        event_poll_inputs();
        assert(last_heading==530 && rotations==previous+1 && !rotary_encoder_pending());
        assert(!status.antenna_to_rotate && !(main_flags&(1u<<FLAG_POLL_BUTTONS)));
        sample(0,4);

        status.knob_function=KNOB_FUNCTION_SELECT_BAND; status.new_band=5; setup=1;
        encoder_cycle(0); event_poll_inputs(); assert(status.new_band==5 && !rotary_encoder_pending());
        setup=0; status.function_status=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
        encoder_cycle(0); event_poll_inputs(); assert(status.new_band==5 && !rotary_encoder_pending());
        status.function_status=0;
    }
    {
        /* Loaded antenna data must not enable band-dependent controls at None.
         * Exercise physical presses and the same events sent by the Controller. */
        unsigned previous_views=views,previous_rx=rx_toggles,previous_menu=menu_actions;
        status.selected_band=0; status.function_status=1u<<FUNC_STATUS_RXANT;
        status.knob_function=KNOB_FUNCTION_RX_ANT; main_flags=0;
        event_sub_button_pressed(); event_process_task(EXT_CTRL_TOGGLE_SUBMENU_BUTTON);
        event_rotate_button_pressed(); event_process_task(EXT_CTRL_TOGGLE_ROTATE_BUTTON);
        sample(0,4); sample(1u<<FLAG_BUTTON_SUBMENU_BIT,4); sample(0,4);
        sample(1u<<FLAG_BUTTON_ROTATE_BIT,4); sample(0,4);
        assert(status.function_status==(1u<<FUNC_STATUS_RXANT));
        assert(status.knob_function==KNOB_FUNCTION_RX_ANT && views==previous_views && !main_flags);
        event_process_task(EXT_CTRL_TOGGLE_RX_ANT_MODE); assert(rx_toggles==previous_rx+1);
        event_pulse_sensor_up(); assert(status.selected_rx_antenna==12);
        active_band=0; i=amp_messages;
        event_process_task(EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1); assert(amp_messages==i);
        status.current_band_portion=1; last_segment=0;
        event_process_task(EXT_CTRL_SEL_BAND_PORTION);
        assert(!last_segment && status.current_band_portion==1);
        event_menu_button_pressed(); event_pulse_sensor_down(); event_pulse_button_pressed();
        assert(menu_actions==previous_menu+2); event_menu_button_pressed();
        status.function_status=0;
        /* A selected band still opens both editors normally. */
        status.selected_band=BAND_6M; rotatable=4;
        event_process_task(EXT_CTRL_TOGGLE_SUBMENU_BUTTON);
        assert(status.knob_function==KNOB_FUNCTION_SET_SUBMENU && (status.function_status&(1u<<FUNC_STATUS_SUBMENU)));
        event_process_task(EXT_CTRL_TOGGLE_SUBMENU_BUTTON);
        event_process_task(EXT_CTRL_TOGGLE_ROTATE_BUTTON);
        assert(status.knob_function==KNOB_FUNCTION_SET_HEADING && status.antenna_to_rotate==3);
        event_process_task(EXT_CTRL_TOGGLE_ROTATE_BUTTON);
        status.selected_band=0; /* The setup chord must also work without a band. */
    }
    {
        uint16_t chord=(1u<<FLAG_BUTTON_ROTATE_BIT)|(1u<<FLAG_BUTTON_SUBMENU_BIT);
        unsigned previous=tx1;
        sample(0,4); sample(chord,4); sample(chord,200);
        sample(1u<<FLAG_BUTTON_ROTATE_BIT,4); /* Interrupted holds do not accumulate. */
        assert(!setup_requests);
        sample(0,4); now=UINT32_MAX-1500u;
        sample(chord,4); sample(chord|1u,299);
        assert(!setup_requests && tx1==previous);
        sample(chord|1u,1); assert(setup_requests==1);
        sample(chord,400); assert(setup_requests==1);
    }
    puts("Inputs: keypad/actions, heading limits, menu ownership, deferred RX, debounce, AUX release, bounded encoder bursts/reversals and confirm ordering passed");
    return 0;
}
