/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef POWERMETER_CALIBRATION_LOG_H
#define POWERMETER_CALIBRATION_LOG_H
#ifdef CAL_MODE
#include <stdarg.h>
#include <stdio.h>
#include "../wmv_bus/bus.h"
#include "../wmv_bus/passive_hold.h"
#include "../wmv_bus/bus_commands.h"
/* Diagnostic builds keep calibration text on the framed bus. Never bind
 * printf directly to the shared bus UART. Drop diagnostics on backpressure. */
static inline void meter_calibration_log(const char *format,...)
{
    char text[48];
    va_list args;
    int count;
    uint8_t offset=0;
    if(passive_hold_active() || !bus_allowed_to_send()) return;
    va_start(args,format); count=vsnprintf(text,sizeof text,format,args); va_end(args);
    if(count<=0) return;
    if((unsigned)count>=sizeof text) count=sizeof text-1;
    while(offset<count) {
        uint8_t n=(uint8_t)(count-offset);
        if(n>BUS_MESSAGE_DATA_SIZE) n=BUS_MESSAGE_DATA_SIZE;
        if(!bus_tx_available() || bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,
           BUS_CMD_ASCII_DATA,n,(const uint8_t *)text+offset)!=WMV_OK) break;
        offset+=n;
    }
}
#define printf(...) meter_calibration_log(__VA_ARGS__)
#endif
#endif
