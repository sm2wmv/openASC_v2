/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "amplifier_presets.h"
#include "main.h"
#include "radio_interface.h"
#include "sequencer.h"
#include "output_routes.h"
#include "computer_interface.h"
#include "band_ctrl.h"
#include "../event_queue.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
enum { WAIT_NONE, WAIT_ANTENNA, WAIT_SEGMENT };
enum { RECALL_QUEUED, RECALL_CONFIRM, RECALL_RESELECT };
enum { MODE_IDLE, MODE_QUEUED, MODE_CONFIRM, MODE_RECHECK };
static uint8_t band,antenna,pending,waiting,sent_antenna,notified_inhibit;
static uint8_t segment_band,segment_number,was_operating,segment_pending,segment_manual,sent_segment;
static uint8_t mode_wait,mode_sequence,requested_operate,recall_state;
static uint32_t sent_at,mode_since,recall_idle_at;
static uint8_t operating(void)
{ return (status.amp_flags&((1u<<AMP_STATUS_MAINS)|(1u<<AMP_STATUS_OPR_STBY)))==3u; }
uint8_t amplifier_mode_pending(void) { return mode_wait!=MODE_IDLE; }
void amplifier_mode_requested(uint8_t sequence)
{
    /* A band change or manual recall may reset presets while the toggle
     * is pending. Keep this inhibit independent of both. */
    requested_operate=!operating();
    mode_sequence=sequence;
    mode_wait=MODE_QUEUED;
    main_update_ptt_status();
}
uint8_t amplifier_mode_confirmation(uint8_t sequence,uint8_t flags,uint8_t op_status)
{
    uint8_t actual=(flags&(1u<<AMP_STATUS_OPR_STBY))!=0;
    if(!mode_wait || !sequence || sequence!=mode_sequence ||
       !(flags&(1u<<AMP_STATUS_MAINS)) || actual!=requested_operate) return 0;
    /* A matching reply proves execution even if its own ACK is still queued.
     * Only remove the mode wait. Normal band, antenna, recall and PTT guards
     * are evaluated after the complete report has been installed. */
    mode_sequence=0;
    if(op_status==(actual ? AMP_OP_STATUS_READY : AMP_OP_STATUS_STDBY)) mode_wait=MODE_IDLE;
    return 1;
}
static void check_queue(void)
{
    if(mode_wait!=MODE_QUEUED && (!waiting || recall_state!=RECALL_QUEUED)) return;
    if(!bus_tx_idle()) return;
    if(mode_wait==MODE_QUEUED) {
        mode_wait=MODE_CONFIRM;
        mode_since=event_queue_time();
    }
    if(waiting && recall_state==RECALL_QUEUED) {
        recall_state=RECALL_CONFIRM;
        recall_idle_at=event_queue_time();
    }
}
static void confirm_mode(void)
{
    uint8_t on,expected;
    if(!mode_wait || mode_wait==MODE_QUEUED) return;
    on=(status.amp_flags&(1u<<AMP_STATUS_MAINS))!=0;
    expected=operating() ? AMP_OP_STATUS_READY : AMP_OP_STATUS_STDBY;
    if(!on) expected=AMP_OP_STATUS_OFF;
    if(status.amp_op_status!=expected) {
        mode_wait=MODE_CONFIRM;
        return;
    }
    /* Untagged fallback for older amplifiers, refusals or a missing reply.
     * A transport ACK can precede the amplifier's foreground action. */
    if((uint32_t)(event_queue_time()-mode_since)<BUS_DEVICE_STATUS_MESSAGE_INTERVAL) return;
    if(!on || operating()==requested_operate || mode_wait==MODE_RECHECK) mode_wait=MODE_IDLE;
    else {
        /* A debounce or interlock can refuse the toggle. Confirm the
         * unchanged state twice, one interval apart, without toggling again. */
        mode_wait=MODE_RECHECK;
        mode_since=event_queue_time();
    }
}
static uint8_t settled(void)
{ return status.amp_op_status==AMP_OP_STATUS_READY || status.amp_op_status==AMP_OP_STATUS_STDBY; }
static uint8_t segment_enabled(void)
{
    return main_get_amp_ctrl_enabled() && main_get_amp_addr() && operating() &&
        status.selected_band && status.selected_band<=BAND_LEGACY_COUNT &&
        band_ctrl_segment_tune_enabled() && status.current_band_portion<=main_get_settings_ptr()->amp_band_seg_count;
}
static uint8_t fresh_segment(void)
{
    uint16_t frequency=radio_get_cat_frequency();
    return frequency && radio_freq_to_band(frequency)==status.selected_band &&
        band_ctrl_frequency_segment(status.selected_band,frequency)==status.current_band_portion;
}
static uint8_t segment_edge(void)
{ return segment_band!=status.selected_band || segment_number!=status.current_band_portion || !was_operating; }
static void remember_segment(void)
{ segment_band=status.selected_band; segment_number=status.current_band_portion; was_operating=operating(); }
static uint8_t enabled(void)
{
    return main_get_amp_ctrl_enabled() && main_get_amp_addr() &&
        (main_get_amp_func_flags()&(1u<<AMP_ANTENNA_PRESETS_ENABLED)) &&
        (status.amp_flags&(1u<<AMP_STATUS_MAINS));
}
uint8_t amplifier_presets_inhibited(void)
{
    return (main_get_amp_ctrl_enabled() && amplifier_mode_pending()) ||
        (enabled() && band==status.selected_band && band && band<=BAND_LEGACY_COUNT &&
        (pending || waiting==WAIT_ANTENNA || antenna!=(status.selected_ant&15u) ||
         status.amp_op_status==AMP_OP_STATUS_ERROR)) ||
        (main_get_amp_ctrl_enabled() && operating() && waiting==WAIT_SEGMENT) ||
        (segment_enabled() && (segment_pending || (segment_edge() && fresh_segment())));
}
void amplifier_presets_reset(void)
{
    pending=waiting=0; band=status.selected_band; antenna=status.selected_ant&15u;
    segment_pending=segment_manual=0; remember_segment();
}
static void await_recall(uint8_t segment)
{
    sent_segment=segment;
    sent_antenna=antenna;
    waiting=segment==99 ? WAIT_ANTENNA : WAIT_SEGMENT;
    recall_state=RECALL_QUEUED;
    sent_at=event_queue_time();
}
void amplifier_presets_manual_recall(uint8_t segment)
{
    /* A transport ACK only confirms delivery. Each successful key press,
     * including a retry, supersedes the earlier target and starts a fresh wait. */
    amplifier_presets_reset();
    /* Operate can take effect while the panel still shows Standby. Its
     * immediate confirmation must not release a later segment request. */
    if(operating() || (amplifier_mode_pending() && requested_operate)) await_recall(segment);
    main_update_ptt_status();
}
void amplifier_presets_segment_selected(void)
{
    /* Explicit selection is also the retry path without CAT. Repeating the
     * current segment is intentional; a normal status packet never retries. */
    remember_segment();
    segment_pending=segment_enabled() ? status.current_band_portion : 0;
    if(waiting && (waiting==WAIT_ANTENNA || segment_pending) &&
       bus_tx_idle() && status.amp_op_status==AMP_OP_STATUS_READY &&
       (uint32_t)(event_queue_time()-sent_at)>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL) waiting=WAIT_NONE;
    segment_manual=1;
    main_update_ptt_status();
}
void amplifier_presets_status_received(void)
{
    check_queue();
    confirm_mode();
    if(!waiting || !bus_tx_idle() || status.amp_band!=band) return;
    if((waiting==WAIT_ANTENNA || (segment_pending && enabled())) && status.amp_antenna_known &&
       (status.amp_op_status==AMP_OP_STATUS_ERROR || (settled() && status.amp_antenna_comb!=sent_antenna))) {
        /* An ignored or failed recall must not retransmit on every report.
         * A different selection may supersede it. A return to the reported
         * antenna needs fresh feedback after the operator changes selection. */
        if(recall_state!=RECALL_QUEUED &&
           (uint32_t)(event_queue_time()-recall_idle_at)>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL) {
            if((status.selected_ant&15u)==sent_antenna) recall_state=RECALL_RESELECT;
            else waiting=WAIT_NONE;
        }
        return;
    }
    if(!settled()) return;
    if(waiting==WAIT_SEGMENT && ((operating() && status.amp_op_status!=AMP_OP_STATUS_READY) ||
       status.amp_segment!=sent_segment ||
       (uint32_t)(event_queue_time()-sent_at)<BUS_DEVICE_STATUS_MESSAGE_INTERVAL)) return;
    if(status.amp_antenna_known) {
        if(status.amp_antenna_comb!=sent_antenna) return;
    } else if((uint32_t)(event_queue_time()-sent_at)<BUS_DEVICE_STATUS_MESSAGE_INTERVAL) return;
    /* Older five-byte status has no combination feedback. Wait at least a
     * complete status interval; six-byte FinnPA status confirms it directly. */
    if(waiting==WAIT_SEGMENT && segment_pending==sent_segment+1u) segment_pending=0;
    waiting=WAIT_NONE;
    if(antenna==sent_antenna) pending=0;
}
void amplifier_presets_poll(void)
{
    uint8_t mask=status.selected_ant&15u,blocked;
    check_queue();
    if(!main_get_amp_ctrl_enabled() || !main_get_amp_addr() || !(status.amp_flags&(1u<<AMP_STATUS_MAINS)) ||
       !status.selected_band || status.selected_band>BAND_LEGACY_COUNT ||
       computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) {
        amplifier_presets_reset();
    } else {
        if(band!=status.selected_band) { band=status.selected_band; antenna=mask; pending=waiting=0; }
        if(!enabled()) pending=0;
        if(mask!=antenna) {
            antenna=mask; pending=enabled() && mask!=0;
            if(waiting && recall_state==RECALL_RESELECT && pending && mask!=sent_antenna &&
               (status.amp_op_status==AMP_OP_STATUS_ERROR ||
                (settled() && status.amp_antenna_known && status.amp_antenna_comb!=mask))) waiting=WAIT_NONE;
        }
        if(segment_edge()) {
            segment_pending=segment_enabled() && fresh_segment() ? status.current_band_portion : 0;
            segment_manual=0;
        }
        remember_segment();
        if(!segment_enabled() || (!segment_manual && !fresh_segment())) segment_pending=0;
        if(pending && !waiting && settled() && status.amp_antenna_known && status.amp_antenna_comb==antenna && status.amp_band==band)
            pending=0;
        if(mask && (segment_pending || (pending && status.amp_band==band)) && !waiting &&
           (status.amp_op_status==AMP_OP_STATUS_READY || (!segment_pending && status.amp_op_status==AMP_OP_STATUS_STDBY) ||
            (pending && status.amp_op_status==AMP_OP_STATUS_ERROR && status.amp_band==band)) &&
           !radio_get_ptt_status() && !sequencer_inputs_held() && !output_routes_critical_busy() &&
           !status.curr_critical_cmd_state && bus_allowed_to_send() && bus_tx_idle()) {
            /* 99 means retain the amplifier's current segment, supported by
             * the original FinnPA. No new command or band numbering is used. */
            uint8_t data[4]={main_get_amp_sub_addr(),band,segment_pending ? segment_pending-1u : 99,antenna};
            if(bus_add_tx_message(bus_get_address(),main_get_amp_addr(),WMV_ACK_REQUEST,
                                  BUS_CMD_AMPLIFIER_TUNE,4,data)==WMV_OK) await_recall(data[2]);
        }
    }
    blocked=amplifier_presets_inhibited();
    if(blocked!=notified_inhibit) { notified_inhibit=blocked; main_update_ptt_status(); }
}
