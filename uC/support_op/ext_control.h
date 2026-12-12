#ifndef SUPPORT_OP_EXT_CONTROL_H
#define SUPPORT_OP_EXT_CONTROL_H

#include <stdint.h>

uint8_t ext_control_read_inputs(void);
uint8_t ext_control_get_priority_state(void);
uint8_t ext_control_get_openasc_ptt_in(void);

void ext_control_run_ptt_asc_set(void);
void ext_control_run_ptt_asc_clr(void);
void ext_control_run_ptt_radio_set(void);
void ext_control_run_ptt_radio_clr(void);
void ext_control_inband_ptt_radio_set(void);
void ext_control_inband_ptt_radio_clr(void);
void ext_control_run_ptt_amp_set(void);
void ext_control_run_ptt_amp_clr(void);
void ext_control_inband_ptt_amp_set(void);
void ext_control_inband_ptt_amp_clr(void);

void ext_control_apply_relays(uint16_t output);
void ext_control_relay_transfer_set(void);
void ext_control_relay_transfer_clr(void);
void ext_control_relay_transfer_clear_all(void);
void ext_control_heartbeat_toggle(void);

#endif
