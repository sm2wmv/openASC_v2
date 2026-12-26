#include "front_panel/amplifier_presets.h"
#include "front_panel/main.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
static uint8_t flags,transmitting,held,routes,idle=1,queue_ok=1,setup;
static unsigned sent,inhibit_updates;
static uint8_t fresh_amp_report;
uint8_t event_amplifier_status_fresh(void) { return fresh_amp_report; }
static uint32_t now;
static uint8_t payload[4];
static struct_setting settings;
static uint8_t segment_enabled,cat_segment,segment_override;
static uint16_t cat_frequency;
struct_setting *main_get_settings_ptr(void) { return &settings; }
unsigned char band_ctrl_segment_tune_enabled(void) { return segment_enabled; }
unsigned char band_ctrl_segment_overridden(void) { return segment_override; }
unsigned int radio_get_cat_frequency(void) { return cat_frequency; }
unsigned char radio_freq_to_band(unsigned int f)
{
    if(f>=14000 && f<=14350) return BAND_20M;
    if(f>=21000 && f<=21500) return BAND_15M;
    return BAND_UNDEFINED;
}
unsigned char band_ctrl_frequency_segment(unsigned char b,unsigned int f) { (void)b; (void)f; return cat_segment; }
unsigned char main_get_amp_ctrl_enabled(void) { return 1; }
unsigned char main_get_amp_addr(void) { return 13; }
unsigned char main_get_amp_sub_addr(void) { return 0; }
unsigned char main_get_amp_func_flags(void) { return flags; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char sequencer_inputs_held(void) { return held; }
uint8_t output_routes_critical_busy(void) { return routes; }
unsigned char computer_interface_is_active(void) { return setup; }
uint32_t event_queue_time(void) { return now; }
void main_update_ptt_status(void) { ++inhibit_updates; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_idle(void) { return idle; }
uint8_t bus_get_address(void) { return 1; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t f,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    assert(from==1 && to==13 && f==WMV_ACK_REQUEST && cmd==BUS_CMD_AMPLIFIER_TUNE && length==4);
    if(!queue_ok) return WMV_FULL;
    memcpy(payload,data,4); ++sent; idle=0; return WMV_OK;
}
static void complete(uint8_t antenna)
{
    idle=1; status.amp_antenna_comb=antenna; status.amp_op_status=AMP_OP_STATUS_READY;
    amplifier_presets_status_received(); amplifier_presets_poll();
}
static void segment_complete(void)
{
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    status.amp_segment=payload[2]; complete(payload[3]);
    assert(!amplifier_presets_inhibited());
}
static void manual_segment_tests(void)
{
    unsigned before=sent;
    flags=segment_enabled=0;
    status.selected_band=status.amp_band=BAND_20M;
    status.selected_ant=0x43; status.amp_antenna_comb=1; status.amp_antenna_known=1;
    status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY;
    status.amp_segment=2; idle=0; now=UINT32_MAX-50u;
    amplifier_presets_manual_recall(2);
    assert(amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited()); /* Still in transport. */
    idle=1;
    amplifier_presets_segment_selected(); /* Relay-only selection cannot acknowledge an amp command. */
    assert(amplifier_presets_inhibited());
    status.amp_band=BAND_40M; complete(1); assert(amplifier_presets_inhibited());
    status.amp_band=BAND_20M; complete(3); assert(amplifier_presets_inhibited());
    status.amp_antenna_comb=1; status.amp_op_status=AMP_OP_STATUS_TUNING;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    /* An explicit retry replaces the old target, even on a previously failed recall. */
    status.amp_op_status=AMP_OP_STATUS_ERROR;
    amplifier_presets_manual_recall(1);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    complete(1); assert(amplifier_presets_inhibited()); /* Earlier segment. */
    status.amp_segment=1; complete(1); assert(!amplifier_presets_inhibited());
    /* Five-byte status has no combination. Require a fresh matching band and segment. */
    status.amp_antenna_known=0;
    amplifier_presets_manual_recall(1);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1;
    complete(0); assert(amplifier_presets_inhibited());
    ++now; status.amp_segment=0; complete(0); assert(amplifier_presets_inhibited());
    status.amp_segment=1; complete(0); assert(!amplifier_presets_inhibited());
    status.amp_flags=1; amplifier_presets_manual_recall(0); assert(!amplifier_presets_inhibited());
    assert(sent==before); /* No automatic transmissions from the manual confirmation path. */
}
static void segment_tests(void)
{
    unsigned before=sent,i;
    settings.amp_band_seg_count=5; flags=0; segment_enabled=1;
    status.selected_band=status.amp_band=BAND_20M; status.selected_ant=3;
    status.current_band_portion=cat_segment=2; status.amp_flags=1; cat_frequency=14200;
    idle=1; status.amp_antenna_known=1; status.amp_antenna_comb=1; status.amp_op_status=AMP_OP_STATUS_READY;
    amplifier_presets_reset(); amplifier_presets_poll(); assert(sent==before);
    status.amp_flags=3; assert(amplifier_presets_inhibited());
    held=1; amplifier_presets_poll(); assert(sent==before);
    status.current_band_portion=cat_segment=4; amplifier_presets_poll();
    held=0; routes=1; amplifier_presets_poll(); assert(sent==before);
    routes=0; transmitting=1; amplifier_presets_poll(); assert(sent==before);
    transmitting=0; amplifier_presets_poll(); assert(sent==++before && payload[2]==3 && payload[3]==1);
    idle=1; status.amp_segment=3; amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; status.amp_segment=2;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    segment_complete();
    for(i=0;i<1000;++i) { amplifier_presets_poll(); amplifier_presets_status_received(); }
    assert(sent==before); /* Stable replies never retrigger a recall. */
    /* An explicit preset retry must still use A1 for every physical TX mask.
     * A switch during the wait neither supersedes nor confirms the command. */
    for(i=1;i<=15;++i) {
        status.selected_ant=0x40u|i;
        amplifier_presets_poll(); assert(sent==before && !amplifier_presets_inhibited());
        amplifier_presets_segment_selected(); amplifier_presets_poll();
        assert(sent==++before && payload[3]==1 && status.selected_ant==(0x40u|i));
        status.selected_ant=6; idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        complete(6); assert(amplifier_presets_inhibited() && sent==before);
        complete(1); assert(!amplifier_presets_inhibited() && sent==before);
    }
    cat_frequency=0; status.current_band_portion=5; amplifier_presets_poll();
    assert(sent==before && !amplifier_presets_inhibited());
    amplifier_presets_segment_selected(); assert(amplifier_presets_inhibited());
    amplifier_presets_poll(); assert(sent==++before && payload[2]==4 && payload[3]==1); segment_complete();
    /* A queued automatic tune loses its authorization when CAT goes stale. */
    cat_frequency=14200; status.current_band_portion=cat_segment=1; held=1;
    amplifier_presets_poll(); assert(amplifier_presets_inhibited());
    cat_frequency=0; amplifier_presets_poll(); held=0; amplifier_presets_poll();
    assert(sent==before && !amplifier_presets_inhibited());
    status.amp_flags=1; amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    status.amp_flags=3; amplifier_presets_poll(); assert(sent==before); /* Operate without CAT needs a manual selection. */
    amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==++before); segment_complete();
    /* Repeat an explicit selection to retry a lost command, without periodic retries. */
    amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==++before);
    idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; amplifier_presets_segment_selected();
    amplifier_presets_poll(); assert(sent==++before); segment_complete();
    status.amp_flags=0; amplifier_presets_poll(); amplifier_presets_segment_selected(); assert(!amplifier_presets_inhibited());
    cat_frequency=14200; status.amp_flags=3; amplifier_presets_poll(); assert(sent==++before); segment_complete();
    /* Disabled segments, empty selection and unsupported installed amp bands never tune. */
    segment_enabled=0; status.current_band_portion=cat_segment=3; amplifier_presets_poll();
    amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    segment_enabled=1; status.selected_ant=0; amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    status.selected_ant=3; amplifier_presets_poll(); assert(sent==++before); segment_complete();
    status.selected_ant=3; status.selected_band=BAND_60M; amplifier_presets_poll();
    amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    status.selected_band=BAND_6M; amplifier_presets_poll(); amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    status.selected_band=BAND_20M; settings.amp_band_seg_count=2;
    amplifier_presets_poll(); amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==before);
    /* S6 may route relays on a station with a three-preset amplifier. */
    settings.amp_band_seg_count=3; status.current_band_portion=cat_segment=6;
    amplifier_presets_poll(); amplifier_presets_segment_selected(); amplifier_presets_poll();
    assert(sent==before && !amplifier_presets_inhibited());
    settings.amp_band_seg_count=6;
    amplifier_presets_segment_selected(); amplifier_presets_poll();
    assert(sent==++before && payload[2]==5 && payload[3]==1); segment_complete();
    settings.amp_band_seg_count=5;
    /* Combine an antenna preset and segment request into one command. */
    flags=1u<<AMP_ANTENNA_PRESETS_ENABLED; amplifier_presets_reset();
    status.selected_ant=5; status.current_band_portion=cat_segment=2;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1 && payload[3]==5); segment_complete();
    puts("Segment tuning: CAT/Operate edges, manual fallback, TX/route guards, matching feedback, no repeats, stale cancellation and coalescing passed");
}
static void ignored_antenna_tests(void)
{
    unsigned before=sent,i;
    flags=1u<<AMP_ANTENNA_PRESETS_ENABLED;
    segment_enabled=0; idle=1; now=UINT32_MAX-50u;
    status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY;
    status.selected_band=status.amp_band=BAND_20M;
    status.selected_ant=status.amp_antenna_comb=1; status.amp_antenna_known=1;
    amplifier_presets_reset();
    status.selected_ant=2; amplifier_presets_poll(); assert(sent==++before);
    for(i=0;i<16;++i) {
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        complete(1); /* Local mode ignored the recall. */
        assert(sent==before && amplifier_presets_inhibited());
    }
    status.selected_ant=1; amplifier_presets_poll();
    assert(sent==before && amplifier_presets_inhibited()); /* Cached status is insufficient. */
    complete(1); assert(!amplifier_presets_inhibited() && sent==before);

    status.selected_ant=2; amplifier_presets_poll(); assert(sent==++before);
    now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL; /* Queue delay is not confirmation time. */
    status.selected_ant=1; amplifier_presets_poll();
    complete(1); assert(sent==before && amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    complete(1); assert(sent==before && !amplifier_presets_inhibited());

    status.selected_ant=2; amplifier_presets_poll(); assert(sent==++before);
    status.selected_ant=3; amplifier_presets_poll();
    complete(1); assert(sent==before && amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    complete(1); assert(sent==++before && payload[3]==3 && amplifier_presets_inhibited());
    idle=1; status.amp_antenna_comb=3; status.amp_op_status=AMP_OP_STATUS_ERROR;
    for(i=0;i<16;++i) {
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        amplifier_presets_status_received(); amplifier_presets_poll();
        assert(sent==before && amplifier_presets_inhibited());
    }
    status.selected_ant=4; amplifier_presets_poll();
    assert(sent==++before && payload[3]==4 && amplifier_presets_inhibited());
    complete(3); assert(sent==before && amplifier_presets_inhibited());
    complete(4); assert(sent==before && !amplifier_presets_inhibited());

    /* A combined automatic segment/antenna recall must keep the requested
     * segment when recovering from an empty combination on that segment. */
    segment_enabled=1; cat_frequency=14200; settings.amp_band_seg_count=3;
    status.current_band_portion=cat_segment=1; amplifier_presets_reset();
    status.current_band_portion=cat_segment=2; status.selected_ant=8;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1 && payload[3]==8);
    idle=1; amplifier_presets_poll();
    status.amp_op_status=AMP_OP_STATUS_ERROR; status.amp_antenna_comb=8;
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); amplifier_presets_poll();
    assert(sent==before && amplifier_presets_inhibited());
    status.selected_ant=4; amplifier_presets_poll();
    assert(sent==++before && payload[2]==1 && payload[3]==4 && amplifier_presets_inhibited());
    segment_complete();

    /* A failed direct amp key must not block a newer numbered segment
     * on another antenna, or replay the old key instead. */
    amplifier_presets_manual_recall(0);
    status.amp_op_status=AMP_OP_STATUS_ERROR;
    amplifier_presets_poll();
    status.current_band_portion=3;
    amplifier_presets_segment_selected();
    status.selected_ant=2; amplifier_presets_poll();
    assert(sent==before && amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); amplifier_presets_poll();
    assert(sent==++before && payload[2]==2 && payload[3]==2 && amplifier_presets_inhibited());
    segment_complete();
}
/* The original FinnPA accepts WMV traffic in LOCAL but only its front panel
 * can move the preset. Keep returning its actual S1 in the status packets. */
static void local_segment_test(void)
{
    unsigned before=sent;
    flags=0; settings.amp_band_seg_count=3; segment_enabled=1;
    status.selected_band=status.amp_band=BAND_15M;
    status.current_band_portion=cat_segment=1; cat_frequency=21040;
    status.amp_segment=0; status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY;
    status.selected_ant=3; status.amp_antenna_comb=1; status.amp_antenna_known=1;
    idle=fresh_amp_report=1; amplifier_presets_reset();
    cat_frequency=21200; status.current_band_portion=cat_segment=2;
    amplifier_presets_poll(); assert(sent==before+1 && payload[2]==1 && amplifier_presets_inhibited());
    cat_frequency=21040; status.current_band_portion=cat_segment=1;
    amplifier_presets_poll(); amplifier_presets_status_received();
    assert(amplifier_presets_inhibited()); /* S2 command still in transport. */
    idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    ++now; amplifier_presets_poll(); assert(amplifier_presets_inhibited()); /* Time alone cannot confirm. */
    status.amp_op_status=AMP_OP_STATUS_TUNING;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_op_status=AMP_OP_STATUS_ERROR;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_op_status=AMP_OP_STATUS_READY; status.amp_band=BAND_20M;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_band=BAND_15M; status.amp_segment=2;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_segment=0; status.amp_antenna_comb=3;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_antenna_comb=1; cat_frequency=0;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    cat_frequency=21040; amplifier_presets_status_received(); amplifier_presets_poll();
    assert(amplifier_presets_inhibited()); /* First matching post-transport report. */
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    ++now; amplifier_presets_poll(); assert(amplifier_presets_inhibited());
    amplifier_presets_status_received(); amplifier_presets_poll();
    assert(!amplifier_presets_inhibited() && sent==before+1);

    /* A deliberate amplifier-only S2 command must still be confirmed as S2,
     * even if CAT subsequently selects S1 and the amp is already there. */
    cat_frequency=21200; status.current_band_portion=cat_segment=2;
    amplifier_presets_manual_recall(1);
    cat_frequency=21040; status.current_band_portion=cat_segment=1;
    amplifier_presets_poll(); now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_segment=1; amplifier_presets_status_received(); amplifier_presets_poll();
    assert(sent==before+2 && payload[2]==0 && amplifier_presets_inhibited());
    segment_complete();
}
static void band_entry_tests(void)
{
    unsigned before=sent;
    flags=1u<<AMP_AUTO_BAND_CTRL_ENABLED;
    settings.amp_band_seg_count=3; segment_enabled=1;
    status.selected_band=status.amp_band=BAND_20M; status.amp_flags=3;
    status.selected_ant=3; status.amp_antenna_comb=1; status.amp_antenna_known=1;
    status.amp_op_status=AMP_OP_STATUS_READY; status.amp_segment=0;
    status.current_band_portion=cat_segment=1; cat_frequency=14040; idle=1;
    amplifier_presets_reset();

    /* A BCD band change initially selects S1. The last CAT reply can still
     * belong to 20 m, and the next reply on 15 m may also resolve to S1. */
    status.selected_band=BAND_15M;
    amplifier_presets_poll(); assert(sent==before && !amplifier_presets_inhibited());
    cat_frequency=21040;
    assert(amplifier_presets_inhibited());
    routes=1; amplifier_presets_poll(); assert(sent==before);
    cat_frequency=0; routes=0;
    amplifier_presets_poll(); assert(sent==before && !amplifier_presets_inhibited());
    cat_frequency=21040;
    amplifier_presets_poll();
    assert(sent==++before && payload[1]==BAND_15M && payload[2]==0 && payload[3]==1);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; complete(1);
    assert(amplifier_presets_inhibited()); /* Still reporting 20 m/S1. */
    status.amp_band=BAND_15M; complete(1); assert(!amplifier_presets_inhibited());
    cat_frequency=0; amplifier_presets_poll(); cat_frequency=21040;
    amplifier_presets_poll(); assert(sent==before && !amplifier_presets_inhibited());

    /* The other timing order: CAT leads band selection and lands in S2. */
    cat_frequency=14200; cat_segment=2; amplifier_presets_poll(); assert(sent==before);
    status.selected_band=BAND_20M; status.current_band_portion=2;
    amplifier_presets_poll();
    assert(sent==++before && payload[1]==BAND_20M && payload[2]==1);
    status.amp_band=BAND_20M; segment_complete();

    /* BCD enters S1 before CAT, but the eventual 15 m frequency belongs
     * to S2. Never send the provisional S1, or revive it on leaving 15 m. */
    status.selected_band=BAND_15M; status.current_band_portion=1;
    amplifier_presets_poll(); assert(sent==before);
    cat_frequency=21200; amplifier_presets_poll(); assert(sent==before);
    status.current_band_portion=2; amplifier_presets_poll();
    assert(sent==++before && payload[1]==BAND_15M && payload[2]==1);
    status.amp_band=BAND_15M; segment_complete();
    status.selected_band=BAND_20M; status.current_band_portion=1;
    amplifier_presets_poll(); assert(sent==before);
    status.selected_band=BAND_UNDEFINED; amplifier_presets_poll();
    cat_frequency=14040; cat_segment=1; amplifier_presets_poll();
    assert(sent==before && !amplifier_presets_inhibited());
    status.selected_band=BAND_20M; segment_enabled=0; amplifier_presets_poll();
    assert(sent==before && !amplifier_presets_inhibited());
}
static void override_recall_test(void)
{
    unsigned before=sent;
    flags=0; settings.amp_band_seg_count=3; segment_enabled=1;
    status.selected_band=status.amp_band=BAND_15M;
    status.current_band_portion=cat_segment=1; cat_frequency=21040;
    status.selected_ant=3; status.amp_antenna_comb=1; status.amp_antenna_known=1;
    status.amp_segment=0; status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY;
    idle=fresh_amp_report=1; amplifier_presets_reset();
    status.current_band_portion=cat_segment=2; cat_frequency=21200;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1);

    /* Press S3 before the automatic S2 has left the bus. A TUNING report
     * permits dispatch as soon as the path is clear, before the next heartbeat. */
    segment_override=1; status.current_band_portion=3;
    status.amp_op_status=AMP_OP_STATUS_TUNING; status.amp_segment=1;
    amplifier_presets_segment_selected(); now+=100;
    amplifier_presets_poll(); assert(sent==before && amplifier_presets_inhibited());
    idle=1; fresh_amp_report=0;
    amplifier_presets_poll(); assert(sent==before);
    fresh_amp_report=1; held=1; amplifier_presets_poll(); assert(sent==before);
    held=0; transmitting=1; amplifier_presets_poll(); assert(sent==before);
    transmitting=0; routes=1; amplifier_presets_poll(); assert(sent==before);
    routes=0; status.curr_critical_cmd_state=1; amplifier_presets_poll(); assert(sent==before);
    status.curr_critical_cmd_state=0; queue_ok=0;
    amplifier_presets_poll(); assert(sent==before && amplifier_presets_inhibited());
    queue_ok=1; amplifier_presets_poll(); assert(sent==++before && payload[2]==2);
    idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1;
    status.amp_segment=2; complete(1); assert(amplifier_presets_inhibited());
    ++now; status.amp_segment=1; complete(1); assert(amplifier_presets_inhibited());
    status.amp_op_status=AMP_OP_STATUS_TUNING; status.amp_segment=2;
    amplifier_presets_status_received(); amplifier_presets_poll();
    assert(sent==before && amplifier_presets_inhibited());
    /* A deliberate retry of S3 also goes through while TUNING. */
    amplifier_presets_segment_selected(); amplifier_presets_poll();
    assert(sent==++before && payload[2]==2);
    segment_complete();

    /* A repeat arriving before feedback still asks for one new S3 recall. */
    amplifier_presets_segment_selected(); amplifier_presets_poll(); assert(sent==++before);
    amplifier_presets_segment_selected(); idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    amplifier_presets_poll(); assert(sent==++before && payload[2]==2);
    segment_complete(); amplifier_presets_poll(); assert(sent==before);

    status.amp_flags=1; amplifier_presets_poll();
    cat_frequency=0; status.amp_flags=3;
    assert(amplifier_presets_inhibited());
    amplifier_presets_poll(); assert(sent==++before && payload[2]==2);
    segment_complete(); segment_override=0;
}
static void tuning_redirect_test(void)
{
    unsigned before=sent;
    flags=0; settings.amp_band_seg_count=3; segment_enabled=1;
    status.selected_band=status.amp_band=BAND_15M;
    status.current_band_portion=cat_segment=1; cat_frequency=21040;
    status.selected_ant=3; status.amp_antenna_comb=1; status.amp_antenna_known=1;
    status.amp_segment=0; status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_TUNING;
    idle=fresh_amp_report=1; amplifier_presets_reset();
    /* Already TUNING with no box recall outstanding. */
    status.current_band_portion=cat_segment=2; cat_frequency=21200;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1);
    status.amp_segment=1; idle=1;
    status.current_band_portion=cat_segment=3; cat_frequency=21350;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==2);
    idle=1; status.amp_segment=2;
    for(unsigned i=0;i<5;++i) {
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        amplifier_presets_status_received(); amplifier_presets_poll();
        assert(sent==before && amplifier_presets_inhibited());
    }
    /* A boundary excursion while blocked must not restart the same tune. */
    routes=1; status.current_band_portion=cat_segment=1; cat_frequency=21040;
    amplifier_presets_poll(); assert(sent==before);
    routes=0; status.current_band_portion=cat_segment=3; cat_frequency=21350;
    amplifier_presets_poll(); assert(sent==before);
    complete(1); assert(!amplifier_presets_inhibited() && sent==before);

    /* An amplifier-only command leaves the box in CAT control. */
    amplifier_presets_manual_recall(0);
    status.amp_op_status=AMP_OP_STATUS_TUNING; status.amp_segment=0;
    status.current_band_portion=cat_segment=2; cat_frequency=21200;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1);
    segment_complete();

    /* The latest key wins over queued CAT and manual choices. */
    status.amp_op_status=AMP_OP_STATUS_TUNING; idle=0;
    status.current_band_portion=cat_segment=1; cat_frequency=21040;
    amplifier_presets_poll();
    segment_override=1; status.current_band_portion=3;
    amplifier_presets_segment_selected(); amplifier_presets_poll();
    status.current_band_portion=2; amplifier_presets_segment_selected(); amplifier_presets_poll();
    assert(sent==before && amplifier_presets_inhibited());
    idle=1; status.amp_op_status=AMP_OP_STATUS_ERROR;
    amplifier_presets_poll(); assert(sent==before && amplifier_presets_inhibited());
    status.amp_op_status=AMP_OP_STATUS_TUNING;
    amplifier_presets_poll(); assert(sent==++before && payload[2]==1);
    status.amp_segment=2; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; complete(1);
    assert(amplifier_presets_inhibited() && sent==before);
    status.amp_segment=1; complete(1); assert(!amplifier_presets_inhibited());
    segment_override=0;
}
static void legacy_startup_test(void)
{
    unsigned before=sent;
    uint8_t expected_segment=1;
    flags=1u<<AMP_AUTO_BAND_CTRL_ENABLED;
    settings.amp_band_seg_count=3; segment_enabled=1;
    status.selected_band=BAND_15M; status.selected_ant=3;
    status.current_band_portion=cat_segment=2; cat_frequency=21150;
    status.amp_band=BAND_UNDEFINED; status.amp_segment=0;
    status.amp_antenna_known=1; status.amp_antenna_comb=0;
    status.amp_op_status=AMP_OP_STATUS_ERROR; status.amp_flags=1;
    fresh_amp_report=idle=1; amplifier_presets_reset();
    amplifier_presets_poll(); assert(sent==before); /* STDBY */
    status.amp_flags=3; fresh_amp_report=0;
    amplifier_presets_poll(); assert(sent==before && amplifier_presets_inhibited());
    fresh_amp_report=1; held=1; amplifier_presets_poll(); assert(sent==before);
    held=0; routes=1; amplifier_presets_poll(); assert(sent==before);
    routes=0; transmitting=1; amplifier_presets_poll(); assert(sent==before);
    transmitting=0;
    status.selected_band=BAND_17M; amplifier_presets_poll(); assert(sent==before);
    status.selected_band=BAND_15M; settings.amp_band_seg_count=5;
    status.current_band_portion=cat_segment=4; amplifier_presets_poll(); assert(sent==before);
    status.current_band_portion=cat_segment=2; status.amp_antenna_comb=3;
    amplifier_presets_poll(); assert(sent==before);
    status.amp_antenna_comb=0;
    status.amp_band=BAND_15M; amplifier_presets_poll(); assert(sent==before); /* Real error on a selected band. */
    status.amp_band=BAND_UNDEFINED; amplifier_presets_poll();
    assert(sent==before+1 && payload[1]==BAND_15M && payload[2]==expected_segment && payload[3]==1);
    idle=1; now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    amplifier_presets_status_received(); amplifier_presets_poll();
    assert(sent==before+1 && amplifier_presets_inhibited()); /* Repeated ERROR cannot retry or unlock. */
    status.amp_band=BAND_15M; status.amp_segment=0; complete(1);
    assert(amplifier_presets_inhibited());
    status.amp_segment=expected_segment; complete(1); assert(!amplifier_presets_inhibited());
}
int main(void)
{
    unsigned i;
    memset(&status,0,sizeof status); status.selected_band=BAND_80M; status.amp_band=BAND_80M;
    status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY; status.amp_antenna_known=1; status.amp_antenna_comb=1;
    /* With the flag clear, every TX/RX combination leaves the old behavior
     * alone: no automatic tune command and no new PTT inhibit. */
    for(i=0;i<256;++i) { status.selected_ant=i; amplifier_presets_poll(); assert(!amplifier_presets_inhibited() && !sent); }
    status.selected_ant=1; flags=1u<<AMP_ANTENNA_PRESETS_ENABLED; amplifier_presets_reset();
    status.selected_ant=3; routes=1; amplifier_presets_poll(); assert(!sent && amplifier_presets_inhibited());
    assert(inhibit_updates==1); /* Poll applies inhibit even without a button callback. */
    status.selected_ant=5; amplifier_presets_poll(); routes=0; transmitting=1; amplifier_presets_poll(); assert(!sent);
    transmitting=0; held=1; amplifier_presets_poll(); assert(!sent);
    held=0; status.curr_critical_cmd_state=1; amplifier_presets_poll(); assert(!sent);
    status.curr_critical_cmd_state=0; queue_ok=0; amplifier_presets_poll(); assert(!sent);
    queue_ok=1; amplifier_presets_poll(); assert(sent==1 && payload[1]==BAND_80M && payload[2]==99 && payload[3]==5);
    for(i=0;i<100;++i) amplifier_presets_poll();
    assert(sent==1); /* Never floods retries. */
    status.amp_antenna_comb=5; amplifier_presets_status_received(); assert(amplifier_presets_inhibited()); /* Still awaiting transport. */
    complete(5); assert(!amplifier_presets_inhibited());
    status.selected_ant=0xa5; status.selected_rx_antenna=7; status.sub_menu_antenna_index=2;
    amplifier_presets_poll(); assert(sent==1); /* RX and submenu changes have no effect. */
    status.selected_ant=2; amplifier_presets_poll(); assert(sent==2);
    status.selected_ant=4; amplifier_presets_poll(); assert(sent==2);
    complete(2); assert(sent==3 && payload[3]==4); complete(4); assert(!amplifier_presets_inhibited());
    /* No command to an off amplifier, including changes made while it is off. */
    status.amp_flags=0; status.selected_ant=8; amplifier_presets_poll(); assert(sent==3 && !amplifier_presets_inhibited());
    status.amp_flags=3; amplifier_presets_poll(); assert(sent==3);
    /* Band selection retains the existing manual preset/band policy. */
    status.selected_band=BAND_40M; status.selected_ant=1; amplifier_presets_poll(); assert(sent==3);
    status.selected_ant=2; amplifier_presets_poll(); assert(sent==3); /* Amplifier still on 80m. */
    amplifier_presets_reset(); status.amp_band=BAND_40M; complete(2); assert(sent==3);
    status.selected_ant=3; amplifier_presets_poll(); assert(sent==4);
    /* Original five-byte status remains supported without pretending it
     * contains antenna feedback. No early ready from a stale status frame. */
    status.amp_antenna_known=0; idle=1; amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; amplifier_presets_status_received(); assert(!amplifier_presets_inhibited());
    status.selected_band=BAND_60M; status.selected_ant=1; amplifier_presets_poll();
    status.selected_ant=2; amplifier_presets_poll(); assert(sent==4 && !amplifier_presets_inhibited());
    status.selected_band=BAND_6M; amplifier_presets_poll(); status.selected_ant=4; amplifier_presets_poll(); assert(sent==4);
    segment_tests();
    manual_segment_tests();
    ignored_antenna_tests();
    local_segment_test();
    band_entry_tests();
    override_recall_test();
    tuning_redirect_test();
    legacy_startup_test();
    puts("Amplifier presets: opt-in policy, old commands/status, TX gating, coalescing, off/RX/submenu exclusions passed"); return 0;
}
