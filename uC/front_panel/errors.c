/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 */
#include <stdint.h>
#include "errors.h"
#include "main.h"
#include "led_control.h"
#include "display_handler.h"
#include "menu.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
static uint16_t errors;
static uint8_t band_address,blocking_band;
static void repaint_errors(void)
{
    if((status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) && menu_curr_pos()==MENU_POS_SHOW_ERRORS)
        display_handler_repaint();
}
unsigned char error_handler_is_ptt_locked(void)
{ return (errors & (uint16_t)~(1u << ERROR_TYPE_ROTATOR_ERROR)) != 0; }
unsigned char error_handler_get_state(unsigned char type)
{ return type < NR_OF_ERRORS && (errors & ((uint16_t)1u << type)) != 0; }
unsigned int error_handler_get_errors(void) { return errors; }
unsigned char error_handler_get_band_address(void) { return band_address; }
unsigned char error_handler_get_blocking_band(void) { return blocking_band; }
static void clear_band_warning(void)
{
    band_address=blocking_band=0;
    menu_band_conflict_cleared();
}
static uint16_t clearable_mask(uint16_t mask)
{
    /* Acknowledgement cannot cure an ongoing loss of bus synchronization.
     * The transport reports the transition only once; retain its error and
     * PTT lock until valid synchronization returns, then allow acknowledgement. */
    if(!bus_allowed_to_send()) mask &= (uint16_t)~(1u<<ERROR_TYPE_BUS_SYNC);
    return mask;
}
void error_handler_clear(unsigned char type)
{
    uint8_t was_set;
    if (type >= NR_OF_ERRORS) return;
    if(!(clearable_mask((uint16_t)1u<<type)&((uint16_t)1u<<type))) return;
    was_set=error_handler_get_state(type);
    errors &= (uint16_t)~((uint16_t)1u << type);
    if(was_set && type==ERROR_TYPE_BAND_IN_USE) clear_band_warning();
    if(was_set) repaint_errors();
    if (!errors) led_set_error(LED_STATE_OFF);
    main_update_ptt_status();
}
static unsigned char clear_errors(uint16_t mask)
{
    mask=clearable_mask(mask);
    uint16_t cleared = errors & mask, copy = cleared;
    unsigned char count = 0;
    while (copy) { count += copy & 1u; copy >>= 1; }
    errors &= (uint16_t)~mask;
    if(cleared&(1u<<ERROR_TYPE_BAND_IN_USE)) clear_band_warning();
    if(count) repaint_errors();
    if(!errors) led_set_error(LED_STATE_OFF);
    main_update_ptt_status();
    return count;
}
unsigned char error_handler_clear_all(void) { return clear_errors(UINT16_MAX); }
unsigned char error_handler_clear_latched(void)
{ return clear_errors((uint16_t)~(1u<<ERROR_TYPE_BAND_IN_USE)); }
void error_handler_set(unsigned char type, unsigned char state, unsigned int data)
{
    if (type >= NR_OF_ERRORS) return;
    if (!state) { error_handler_clear(type); return; }
    if(type==ERROR_TYPE_BAND_IN_USE) {
        uint8_t address=data && data<255 ? (uint8_t)data : 0,band=0;
        if(address) {
            const bus_struct_ping_status *p=bus_ping_get_ping_data(address-1u);
            if(p->addr==address && p->device_type==DEVICE_ID_MAINBOX &&
               (p->flags&(1u<<PING_FLAG_DEV_PRESENT)) && p->data[1]<=BAND_MAX) band=p->data[1];
        }
        /* The blocking peer/band can change while the warning stays active. */
        if(address!=band_address || band!=blocking_band) {
            band_address=address; blocking_band=band; repaint_errors();
        }
    }
    if (error_handler_get_state(type)) return;
    errors |= (uint16_t)1u << type;
    if (type != ERROR_TYPE_ROTATOR_ERROR) main_process_lock(1);
    main_update_ptt_status();
    led_set_error(LED_STATE_ON);
    clear_screensaver_timer();
    menu_open_errors();
}
