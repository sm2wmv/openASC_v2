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
static uint32_t now;
static uint8_t payload[4];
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
int main(void)
{
    unsigned i;
    memset(&status,0,sizeof status); status.selected_band=BAND_80M; status.amp_band=BAND_80M;
    status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY; status.amp_antenna_known=1; status.amp_antenna_comb=1;
    /* With the flag clear, every TX/RX combination leaves the old behavior
     * alone: no automatic tune command and no new PTT inhibit. */
    for(i=0;i<256;++i) { status.selected_ant=i; amplifier_presets_poll(); assert(!amplifier_presets_inhibited() && !sent); }
    status.selected_ant=1; flags=1u<<AMP_ANTENNA_PRESETS_ENABLED; amplifier_presets_manual_recall();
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
    amplifier_presets_manual_recall(); status.amp_band=BAND_40M; complete(2); assert(sent==3);
    status.selected_ant=3; amplifier_presets_poll(); assert(sent==4);
    /* Original five-byte status remains supported without pretending it
     * contains antenna feedback. No early ready from a stale status frame. */
    status.amp_antenna_known=0; idle=1; amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; amplifier_presets_status_received(); assert(!amplifier_presets_inhibited());
    status.selected_band=BAND_60M; status.selected_ant=1; amplifier_presets_poll();
    status.selected_ant=2; amplifier_presets_poll(); assert(sent==4 && !amplifier_presets_inhibited());
    status.selected_band=BAND_6M; amplifier_presets_poll(); status.selected_ant=4; amplifier_presets_poll(); assert(sent==4);
    puts("Amplifier presets: opt-in policy, old commands/status, TX gating, coalescing, off/RX/submenu exclusions passed"); return 0;
}
