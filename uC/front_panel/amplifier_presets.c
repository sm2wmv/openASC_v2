/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "amplifier_presets.h"
#include "main.h"
#include "radio_interface.h"
#include "sequencer.h"
#include "output_routes.h"
#include "computer_interface.h"
#include "../event_queue.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
static uint8_t band,antenna,pending,waiting,sent_antenna,notified_inhibit;
static uint32_t sent_at;
static uint8_t enabled(void)
{
    return main_get_amp_ctrl_enabled() && main_get_amp_addr() &&
        (main_get_amp_func_flags()&(1u<<AMP_ANTENNA_PRESETS_ENABLED)) &&
        (status.amp_flags&(1u<<AMP_STATUS_MAINS));
}
uint8_t amplifier_presets_inhibited(void)
{
    return enabled() && band==status.selected_band && band && band<=BAND_LEGACY_COUNT &&
        (pending || waiting || antenna!=(status.selected_ant&15u));
}
void amplifier_presets_manual_recall(void)
{
    pending=waiting=0; band=status.selected_band; antenna=status.selected_ant&15u;
}
void amplifier_presets_status_received(void)
{
    if(!waiting || !bus_tx_idle() || status.amp_band!=band) return;
    if(status.amp_op_status!=AMP_OP_STATUS_READY && status.amp_op_status!=AMP_OP_STATUS_STDBY) return;
    if(status.amp_antenna_known) {
        if(status.amp_antenna_comb!=sent_antenna) return;
    } else if((uint32_t)(event_queue_time()-sent_at)<BUS_DEVICE_STATUS_MESSAGE_INTERVAL) return;
    /* Older five-byte status has no combination feedback. Wait at least a
     * complete status interval; six-byte FinnPA status confirms it directly. */
    waiting=0;
    if(antenna==sent_antenna) pending=0;
}
void amplifier_presets_poll(void)
{
    uint8_t mask=status.selected_ant&15u,blocked;
    if(!enabled() || !status.selected_band || status.selected_band>BAND_LEGACY_COUNT ||
       computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) {
        amplifier_presets_manual_recall();
    } else if(band!=status.selected_band) {
        /* Band selection, including its default antenna, keeps the established
         * band-change/segment-button behavior. This option follows TX buttons. */
        amplifier_presets_manual_recall();
    } else {
        if(mask!=antenna) { antenna=mask; pending=mask!=0; }
        if(pending && !waiting && status.amp_antenna_known && status.amp_antenna_comb==antenna && status.amp_band==band)
            pending=0;
        if(pending && !waiting && status.amp_band==band &&
           (status.amp_op_status==AMP_OP_STATUS_READY || status.amp_op_status==AMP_OP_STATUS_STDBY) &&
           !radio_get_ptt_status() && !sequencer_inputs_held() && !output_routes_critical_busy() &&
           !status.curr_critical_cmd_state && bus_allowed_to_send() && bus_tx_idle()) {
            /* 99 means retain the amplifier's current segment, supported by
             * the original FinnPA. No new command or band numbering is used. */
            uint8_t data[4]={main_get_amp_sub_addr(),band,99,antenna};
            sent_antenna=antenna; waiting=1; sent_at=event_queue_time();
            if(bus_add_tx_message(bus_get_address(),main_get_amp_addr(),WMV_ACK_REQUEST,
                                  BUS_CMD_AMPLIFIER_TUNE,4,data)!=WMV_OK) waiting=0;
        }
    }
    blocked=amplifier_presets_inhibited();
    if(blocked!=notified_inhibit) { notified_inhibit=blocked; main_update_ptt_status(); }
}
