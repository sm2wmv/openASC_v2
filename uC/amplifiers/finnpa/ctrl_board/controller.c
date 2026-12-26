/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 * Application state belongs exclusively to the foreground loop.
 */
#include <string.h>
#include "main.h"
#include "ext_control.h"
#include "motor_control.h"
#include "presets.h"
#include "../../../wmv_bus/bus_ping.h"
#ifdef OPENASC_FINNPA_HOLD
#include "../../../wmv_bus/passive_hold.h"
#endif
main_struct_status main_status;
static uint16_t now,mains_elapsed,operate_elapsed,inputs_elapsed,status_elapsed,relay_started;
static uint8_t tuning,tuned,tune_error,ptt_accepted,previous_ptt,report_to;
static uint8_t target_samples,settle_samples;
#ifdef WMV_UPDATE_PROTOTYPE
static uint8_t held;
#endif
enum { TARGET_STABLE_SAMPLES=2, TARGET_SETTLE_SAMPLES=8 };
static uint8_t remote_desired,remote_state,remote_address,release_failed;
/* Read by the bus ISR. Only a new submission can arm a press again. */
static volatile uint8_t remote_press_valid;
static uint16_t release_retry;
enum { REMOTE_IDLE, REMOTE_PRESSED, REMOTE_RELEASING, REMOTE_RETRY };
static uint8_t local_band,local_segment;
static void cancel_remote_press(void)
{
    remote_press_valid=0;
    remote_desired=0;
}
uint8_t bus_application_tx_permitted(const BUS_MESSAGE *message)
{
    /* Check before each frame, including after OPEN and on ACK retries.
     * Releasing the button must never cancel an OFF to the original box. */
    if(message->cmd!=BUS_CMD_SET_PTT_STATUS) return 1;
    return message->length==2 && (!message->data[1] ||
        (remote_press_valid && ext_control_remote_ptt_pressed()));
}
static uint8_t selected_mode(void)
{ return (ext_control_get_curr_state()&(1u<<EXT_CONTROL_MODE_SW_BIT)) ? MODE_LOCAL : MODE_REMOTE; }
static uint16_t advance(uint16_t value,uint16_t elapsed,uint16_t limit)
{ return elapsed>=limit-value ? limit : value+elapsed; }
uint8_t main_get_band_index(uint8_t band)
{
    switch(band) {
    case BAND_160M: return 0; case BAND_80M: return 1; case BAND_40M: return 2;
    case BAND_20M: return 3; case BAND_15M: return 4; case BAND_10M: return 5;
    default: return FINNPA_INVALID_BAND;
    }
}
static void changed(void)
{
    if(main_status.parent_addr) report_to=main_status.parent_addr;
    status_elapsed=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
}
static void update_status(void)
{
    uint8_t state;
    if(!(main_status.amp_flags&(1u<<AMP_STATUS_MAINS))) state=AMP_OP_STATUS_OFF;
    else if(tune_error || presets_faulted() || !motor_control_feedback_valid()) state=AMP_OP_STATUS_ERROR;
    else if(tuning) state=AMP_OP_STATUS_TUNING;
    else if(!(main_status.amp_flags&(1u<<AMP_STATUS_OPR_STBY))) state=AMP_OP_STATUS_STDBY;
    else state=tuned ? AMP_OP_STATUS_READY : AMP_OP_STATUS_ERROR;
    if(state!=main_status.amp_op_status) { main_status.amp_op_status=state; changed(); }
}
static void stop_motors(void)
{
    motor_control_stepper_off(0); motor_control_stepper_off(1);
    main_status.tune_sequence_flags=0; tuning=0;
}
static void fail_tune(void)
{ stop_motors(); tune_error=1; tuned=0; update_status(); changed(); }
#ifdef WMV_UPDATE_PROTOTYPE
#ifdef OPENASC_FINNPA_HOLD
uint8_t finnpa_maintenance_idle(void)
{
    /* An update must never cut power to an operating or cooling amplifier.
     * Do not block normal operation until the operator has turned it off. */
    return !(main_status.amp_flags&((1u<<AMP_STATUS_MAINS)|(1u<<AMP_STATUS_OPR_STBY))) &&
           main_status.amp_op_status==AMP_OP_STATUS_OFF && ext_control_maintenance_idle() &&
           !ptt_accepted && !remote_desired && remote_state==REMOTE_IDLE &&
           !tuning && motor_control_result(0)!=MOTOR_MOVING &&
           motor_control_result(1)!=MOTOR_MOVING && !presets_busy();
}
#endif
void finnpa_hold_begin(void)
{
    if(held) return;
    held=1;
    cancel_remote_press(); ptt_accepted=0;
    ext_control_ptt_service(0,now);
    if(tuning) fail_tune(); else stop_motors();
}
uint8_t finnpa_hold_ready(void)
{
#ifdef OPENASC_FINNPA_HOLD
    return held && finnpa_maintenance_idle();
#else
    return held && !ext_control_get_ptt_input_state() && !ext_control_switching_blocked() &&
           remote_state==REMOTE_IDLE && !tuning && motor_control_result(0)!=MOTOR_MOVING &&
           motor_control_result(1)!=MOTOR_MOVING;
#endif
}
uint8_t finnpa_hold_end(void)
{
    if(!finnpa_hold_ready()) return 0;
    /* Debounce continues during hold. Apply the physical mode without
     * replaying button edges or starting a motor. */
    main_status.mode=selected_mode();
    held=0;
    return 1;
}
#endif
static void check_motion(uint8_t motor_due)
{
    uint8_t i;
    if(motor_due) motor_control_process(now);
    if((tuning || tuned) && !motor_control_feedback_valid()) {
        fail_tune();
        return;
    }
    for(i=0;i<MOTOR_COUNT;++i) {
        uint8_t result=motor_control_result(i);
        if(result==MOTOR_FAULT) {
            fail_tune();
            return;
        }
        if(tuning && result==MOTOR_DONE) main_status.tune_sequence_flags&=~(1u<<i);
    }
    if(!tuning) return;
    if((uint16_t)(now-relay_started)>=BAND_RELAY_SETTLE_MS)
        main_status.tune_sequence_flags&=~(1u<<TUNE_SEQUENCE_RELAY_DONE);
    /* A single ADC spike can cross a target. Recheck both pots after the
     * motors stop, including a motor already at its target on entry. */
    if(motor_due && !(main_status.tune_sequence_flags&((1u<<TUNE_SEQUENCE_TUNE_DONE)|(1u<<TUNE_SEQUENCE_LOAD_DONE)))) {
        if(!motor_control_targets_reached()) target_samples=0;
        else if(target_samples<TARGET_STABLE_SAMPLES) ++target_samples;
        if(++settle_samples>=TARGET_SETTLE_SAMPLES && target_samples<TARGET_STABLE_SAMPLES) {
            fail_tune();
            return;
        }
    }
    if(!main_status.tune_sequence_flags && target_samples>=TARGET_STABLE_SAMPLES) {
        tuning=0;
        tuned=1;
    }
}
static uint8_t recall(uint8_t band,uint8_t segment,uint8_t combination,uint8_t local)
{
    uint16_t tune,load; uint8_t index=main_get_band_index(band);
    if(ext_control_switching_blocked() || !(main_status.amp_flags&(1u<<AMP_STATUS_MAINS))) return 0;
    if(!presets_get(index,segment,combination,&tune,&load)) return 0;
    if(!motor_control_position_valid(0,tune) || !motor_control_position_valid(1,load)) {
        /* An empty preset must not drive to 0xffff. Local selection can still
         * select a band for establishing its first preset with jog + Save. */
        main_status.curr_ant_comb=combination; /* Local Save belongs to this empty slot. */
        if(local && ext_control_activate_band_relay(band)) {
            main_status.curr_band=band; main_status.curr_segment=segment;
        }
        fail_tune(); return 0;
    }
    /* Keep a running motor's no-progress deadline across automatic retargets. */
    if(!tuning) stop_motors();
    if(!ext_control_activate_band_relay(band)) { fail_tune(); return 0; }
    main_status.curr_band=band; main_status.curr_segment=segment; main_status.curr_ant_comb=combination;
    tuning=1; tuned=tune_error=0; relay_started=now;
    target_samples=settle_samples=0;
    main_status.tune_sequence_flags=(1u<<TUNE_SEQUENCE_TUNE_DONE)|(1u<<TUNE_SEQUENCE_LOAD_DONE)|(1u<<TUNE_SEQUENCE_RELAY_DONE);
    if(!motor_control_goto(0,tune,now) || !motor_control_goto(1,load,now)) { fail_tune(); return 0; }
    update_status(); changed(); return 1;
}
static void read_local_selection(void)
{
    uint16_t bits=ext_control_get_curr_state();
    local_band=ext_control_get_current_band_pos();
    if(bits&(1u<<EXT_CONTROL_SEGMENT_HIGH_BIT)) local_segment=BAND_SEGMENT_HIGH;
    else if(bits&(1u<<EXT_CONTROL_SEGMENT_LOW_BIT)) local_segment=BAND_SEGMENT_LOW;
    else local_segment=BAND_SEGMENT_MID;
}
static void local_inputs(uint16_t edges)
{
    uint16_t bits=ext_control_get_curr_state(); uint8_t motor,mode_changed;
    mode_changed=(edges&(1u<<EXT_CONTROL_MODE_SW_BIT))!=0;
    if(mode_changed) {
        if(tuning) fail_tune(); else stop_motors();
        main_status.mode=selected_mode();
    }
    if(edges&(1u<<EXT_CONTROL_DISPLAY_UP_BIT)) {
        if((bits&(1u<<EXT_CONTROL_DISPLAY_UP_BIT)) && main_status.parent_addr &&
           (main_status.amp_flags&(1u<<AMP_STATUS_MAINS)) && bus_allowed_to_send() &&
           remote_state!=REMOTE_RETRY) remote_desired=1;
        else cancel_remote_press();
    }
    if(main_status.mode!=MODE_LOCAL) return;
    read_local_selection();
    if(!mode_changed) for(motor=0;motor<MOTOR_COUNT;++motor) {
        uint16_t up=1u<<(motor ? EXT_CONTROL_LOAD_UP_BIT : EXT_CONTROL_TUNE_UP_BIT);
        uint16_t down=1u<<(motor ? EXT_CONTROL_LOAD_DOWN_BIT : EXT_CONTROL_TUNE_DOWN_BIT);
        if(edges&(up|down)) {
            uint16_t pressed=bits&(up|down);
            if(tuning) {
                /* Releasing a key held before Recall is not a new jog. */
                if(!(edges&pressed)) continue;
                fail_tune();
            }
            /* Manual capacitor adjustment under RF is an intentional feature. */
            motor_control_jog(motor,pressed==up ? MOTOR_DIR_CCW : pressed==down ? MOTOR_DIR_CW : MOTOR_DIR_NONE,now);
        }
    }
    if((edges&bits)&(1u<<EXT_CONTROL_RECALL_BIT)) {
        recall(local_band,local_segment,main_status.curr_ant_comb,1);
        return;
    }
    if((edges&bits)&(1u<<EXT_CONTROL_SAVE_BIT)) {
        uint16_t tune=motor_control_get_curr_pos(0),load=motor_control_get_curr_pos(1);
        if(!(main_status.amp_flags&(1u<<AMP_STATUS_MAINS)) || tuning ||
           motor_control_result(0)==MOTOR_MOVING || motor_control_result(1)==MOTOR_MOVING) return;
        if(motor_control_position_valid(0,tune) && motor_control_position_valid(1,load) &&
           presets_save(main_get_band_index(local_band),local_segment,main_status.curr_ant_comb,tune,load)) {
            if(local_band==ext_control_get_active_band()) {
                tuned=1; tune_error=0; main_status.curr_segment=local_segment; update_status(); changed();
            }
        }
    }
}
void controller_init(void)
{
#ifdef WMV_UPDATE_PROTOTYPE
    held=0;
#endif
    memset(&main_status,0,sizeof main_status); now=inputs_elapsed=status_elapsed=relay_started=0;
    mains_elapsed=OPERATE_MAINS_LIMIT; operate_elapsed=OPERATE_STBY_OPERATE_LIMIT;
    tuning=tuned=tune_error=ptt_accepted=report_to=remote_address=0;
    cancel_remote_press();
    remote_state=REMOTE_IDLE; release_failed=0; release_retry=0;
    ext_control_init(); motor_control_init(); presets_init();
    previous_ptt=ext_control_get_ptt_input_state(); /* Never key on a held input at boot. */
    main_status.mode=selected_mode();
    read_local_selection(); main_status.amp_op_status=AMP_OP_STATUS_OFF;
}
static bus_result send_status(uint8_t destination,uint8_t toggle_sequence)
{
    uint8_t data[7]={0,main_status.amp_flags,main_status.amp_op_status,main_status.curr_band,
                     main_status.curr_segment,main_status.curr_ant_comb,toggle_sequence};
    return bus_add_tx_message(BUS_ADDR,destination,destination ? WMV_ACK_REQUEST : 0,
                             BUS_CMD_AMPLIFIER_GET_STATUS,toggle_sequence ? 7 : 6,data);
}
void bus_parse_message(const BUS_MESSAGE *m)
{
    if(!m || !m->from_addr) return;
#ifdef OPENASC_FINNPA_HOLD
    /* Process maintenance traffic even while ordinary commands are muted. */
    if(!m->to_addr && m->cmd!=BUS_CMD_PING) {
        passive_hold_receive(m);
        return;
    }
#endif
    if(m->cmd==BUS_CMD_PING) {
        if(m->length) bus_ping_new_stamp(m->from_addr,m->data[0],m->length-1u,(uint8_t *)m->data+1);
        return;
    }
    /* Commands address this amplifier, subaddress zero. Transport owns ACKs. */
#ifdef WMV_UPDATE_PROTOTYPE
    if(held) return;
#endif
    if(m->to_addr!=BUS_ADDR || !m->length || m->data[0]!=0) return;
    if(m->cmd==BUS_CMD_AMPLIFIER_GET_STATUS && m->length==1) { report_to=m->from_addr; return; }
    if(m->cmd==BUS_CMD_AMPLIFIER_TUNE) {
        if(m->length==4 && main_status.mode==MODE_REMOTE) {
            uint8_t band=m->data[1]==99 ? main_status.curr_band : m->data[1];
            uint8_t segment=m->data[2]==99 ? main_status.curr_segment : m->data[2];
            recall(band,segment,m->data[3],0);
        }
        return;
    }
    if(m->length!=1 || ext_control_switching_blocked()) return;
    if(m->cmd==BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS && mains_elapsed>=OPERATE_MAINS_LIMIT) {
        if(main_status.amp_flags&(1u<<AMP_STATUS_MAINS)) {
            if(!ext_control_set_mains_off()) return;
            stop_motors(); tuned=0; cancel_remote_press(); main_status.amp_flags=0; update_status(); changed();
            main_status.parent_addr=0;
        } else {
            if(!ext_control_set_mains_on()) return;
            main_status.parent_addr=m->from_addr; main_status.amp_flags=1u<<AMP_STATUS_MAINS;
            tuned=tune_error=0; update_status(); changed();
        }
        mains_elapsed=0;
    } else if(m->cmd==BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS &&
              operate_elapsed>=OPERATE_STBY_OPERATE_LIMIT && (main_status.amp_flags&(1u<<AMP_STATUS_MAINS))) {
        if(main_status.amp_flags&(1u<<AMP_STATUS_OPR_STBY)) {
            if(!ext_control_set_hv_off()) return;
            main_status.amp_flags&=~(1u<<AMP_STATUS_OPR_STBY);
        } else {
            if(!ext_control_set_hv_on()) return;
            main_status.amp_flags|=1u<<AMP_STATUS_OPR_STBY;
        }
        operate_elapsed=0; update_status(); changed();
#ifdef WMV_TRANSACTIONS
        if((m->flags&WMV_ACK_REQUEST) && (m->flags&WMV_SEQUENCE_MASK)) {
            /* Echo only this accepted toggle. If the FIFO is full, leave the
             * ordinary reports pending without tagging a later snapshot. */
            bus_result result=send_status(m->from_addr,m->flags&WMV_SEQUENCE_MASK);
            if(result==WMV_OK && report_to==m->from_addr) report_to=0;
        }
#endif
    }
}
void bus_application_faults(uint8_t faults)
{
    if(!(faults&(WMV_FAULT_SYNC|WMV_FAULT_DELIVERY|WMV_FAULT_TX))) return;
    /* A lost press must never turn into a delayed key after recovery. */
    cancel_remote_press();
    if(remote_state==REMOTE_RELEASING) release_failed=1;
}
static void report(void)
{
    if(!bus_allowed_to_send()) {
        cancel_remote_press();
        return;
    }
    if(remote_state==REMOTE_RELEASING) {
        /* Enqueueing OFF is not delivery. Drain any fault raised by the ISR
         * that removed the last entry before accepting an empty queue. */
        if(bus_tx_available()!=BUS_TX_QUEUE_SIZE) return;
        bus_check_tx_status();
        remote_state=release_failed ? REMOTE_RETRY : REMOTE_IDLE;
        release_retry=0;
    }
    if(!bus_tx_available()) return;
    /* Retain the original destination through a mains/ownership change.
     * Only OFF is retried, at most once per status interval. */
    if((remote_state==REMOTE_PRESSED && (!remote_press_valid || remote_address!=main_status.parent_addr)) ||
       (remote_state==REMOTE_RETRY && release_retry>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL)) {
        uint8_t data[2]={0,0};
        if(bus_add_tx_message(BUS_ADDR,remote_address,WMV_ACK_REQUEST,BUS_CMD_SET_PTT_STATUS,2,data)==WMV_OK) {
            release_failed=0;
            remote_state=REMOTE_RELEASING;
            return;
        }
        /* The original box may have lost its slot. Retain the release,
         * but keep broadcasting status while waiting to retry it. */
        remote_state=REMOTE_RETRY; release_retry=0;
        cancel_remote_press();
    }
    if(remote_desired && remote_state==REMOTE_IDLE && main_status.parent_addr) {
        uint8_t data[2]={0,1};
        bus_result result;
        remote_press_valid=1;
        result=bus_add_tx_message(BUS_ADDR,main_status.parent_addr,WMV_ACK_REQUEST,BUS_CMD_SET_PTT_STATUS,2,data);
        if(result==WMV_OK) {
            remote_address=main_status.parent_addr; remote_state=REMOTE_PRESSED;
            return;
        }
        if(result!=WMV_FULL) cancel_remote_press();
    }
    if(report_to) {
        bus_result result=send_status(report_to,0);
        if(result==WMV_OK || result==WMV_INVALID) report_to=0;
        if(result==WMV_OK) return;
    }
    if(status_elapsed>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL && send_status(BUS_BROADCAST_ADDR,0)==WMV_OK) status_elapsed=0;
}
void controller_poll(uint16_t elapsed,uint8_t motor_due)
{
    uint8_t raw=ext_control_get_ptt_input_state();
    now+=elapsed;
    mains_elapsed=advance(mains_elapsed,elapsed,OPERATE_MAINS_LIMIT);
    operate_elapsed=advance(operate_elapsed,elapsed,OPERATE_STBY_OPERATE_LIMIT);
    status_elapsed=advance(status_elapsed,elapsed,BUS_DEVICE_STATUS_MESSAGE_INTERVAL);
    if(remote_state==REMOTE_RETRY)
        release_retry=advance(release_retry,elapsed,BUS_DEVICE_STATUS_MESSAGE_INTERVAL);
#ifdef WMV_UPDATE_PROTOTYPE
    if(held) {
        /* Service release timing and consume input edges without queuing a
         * later jog, recall, remote key press or mains change. */
        previous_ptt=raw;
        ext_control_ptt_service(0,now);
        inputs_elapsed=advance(inputs_elapsed,elapsed,5);
        if(inputs_elapsed>=5) { inputs_elapsed=0; (void)ext_control_poll_inputs(); }
        check_motion(motor_due);
        presets_poll(); report();
        return;
    }
#endif
    /* Release PTT before slower input/storage work. A rejected rising edge
     * needs a release/repress, so completing a recall cannot key a held input. */
    if(!raw) ptt_accepted=0;
    else if(!previous_ptt && main_status.amp_op_status==AMP_OP_STATUS_READY) {
        /* Timer1 may not be due. Sample both pots without taking an extra
         * motor step before allowing even the first TX/RX relay edge. */
        if(!motor_due) motor_control_sample_feedback();
        ptt_accepted=1;
    }
    previous_ptt=raw;
    if(main_status.amp_op_status!=AMP_OP_STATUS_READY) ptt_accepted=0;
    if(!ptt_accepted) ext_control_ptt_service(0,now);
    check_motion(motor_due);
    inputs_elapsed=advance(inputs_elapsed,elapsed,5);
    if(inputs_elapsed>=5) { inputs_elapsed=0; local_inputs(ext_control_poll_inputs()); }
    update_status();
    if(main_status.amp_op_status!=AMP_OP_STATUS_READY || !ext_control_get_ptt_input_state())
        ptt_accepted=0;
    if(raw) ext_control_ptt_service(ptt_accepted,now);
    presets_poll(); report();
}
