/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../wmv_bus/bus.h"
#include "main.h"
#include "errors.h"
void bus_application_tx_changed(void) { main_update_critical_list(); }
void bus_application_faults(uint8_t faults)
{
    if (faults & WMV_FAULT_SYNC) error_handler_set(ERROR_TYPE_BUS_SYNC, 1, 0);
    if (faults & (WMV_FAULT_DELIVERY | WMV_FAULT_TX)) error_handler_set(ERROR_TYPE_BUS_RESEND, 1, 0);
}
