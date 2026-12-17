/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
#include "main.h"
#include "errors.h"
#include "../internal_comm.h"
uint8_t bus_application_tx_permitted(const BUS_MESSAGE *message)
{
    uint8_t address=message->to_addr,command=message->cmd;
#ifdef OPENASC_GATEWAY
    /* The PA must be off to update it. Its normal mains policy cannot
     * also suppress the session-scoped loader messages. */
    if(command>=WMV_FRAGMENT && command<=WMV_RELEASED) return 1;
#endif
    /* The legacy mains toggle is the power-on request while mains is OFF.
     * Apply this to all callers, including the remote terminal. */
    return !address || !main_get_amp_ctrl_enabled() || address!=main_get_amp_addr() ||
        (status.amp_flags&(1u<<AMP_STATUS_MAINS)) || command==BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS;
}
void bus_application_tx_changed(void) { main_update_critical_list(); }
void bus_application_faults(uint8_t faults)
{
    if (faults & WMV_FAULT_SYNC) error_handler_set(ERROR_TYPE_BUS_SYNC, 1, 0);
    if (faults & (WMV_FAULT_DELIVERY | WMV_FAULT_TX)) error_handler_set(ERROR_TYPE_BUS_RESEND, 1, 0);
}
void internal_comm_application_faults(unsigned char faults)
{
    if (faults & SL_FAULT_DELIVERY) error_handler_set(ERROR_TYPE_INT_COMM_RESEND, 1, 0);
    if (faults & SL_FAULT_RX_FULL) error_handler_set(ERROR_TYPE_INT_COMM_RX_FULL, 1, 0);
    if (faults & SL_FAULT_TX_FULL) error_handler_set(ERROR_TYPE_INT_COMM_TX_FULL, 1, 0);
}
