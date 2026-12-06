/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 */
#include <stdint.h>
#include "errors.h"
#include "main.h"
#include "led_control.h"
#include "display_handler.h"
#include "menu.h"
static uint16_t errors;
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
void error_handler_clear(unsigned char type)
{
    if (type >= NR_OF_ERRORS) return;
    if(error_handler_get_state(type)) repaint_errors();
    errors &= (uint16_t)~((uint16_t)1u << type);
    if (!errors) led_set_error(LED_STATE_OFF);
    main_update_ptt_status();
}
static unsigned char clear_errors(uint16_t mask)
{
    uint16_t copy = errors & mask;
    unsigned char count = 0;
    while (copy) { count += copy & 1u; copy >>= 1; }
    errors &= (uint16_t)~mask;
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
    (void)data; /* Legacy API supplied diagnostics that were never displayed/read. */
    if (type >= NR_OF_ERRORS) return;
    if (!state) { error_handler_clear(type); return; }
    if (error_handler_get_state(type)) return;
    errors |= (uint16_t)1u << type;
    if (type != ERROR_TYPE_ROTATOR_ERROR) main_process_lock(1);
    main_update_ptt_status();
    led_set_error(LED_STATE_ON);
    led_set_menu(LED_STATE_ON);
    clear_screensaver_timer();
    menu_reset(); menu_set_pos(MENU_POS_SHOW_ERRORS);
    status.function_status |= (1u << FUNC_STATUS_MENU_ACTIVE);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_MENU);
}
