/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * GPIO updates preserve unrelated pins; network status changes only on change.
 */
#include <avr/io.h>
#include <stdint.h>
#include "led_control.h"
#include "board.h"
#include "../global.h"
static uint16_t led_status;
static uint8_t led_ptt_status,dirty;
static void pin(volatile uint8_t *port,uint8_t mask,uint8_t high)
{ if(high) *port|=mask; else *port&=(uint8_t)~mask; }
static void indicator(volatile uint8_t *port,uint8_t pin_bit,uint8_t status_bit,enum enum_led_state state)
{
    uint16_t before=led_status,mask=1u<<status_bit;
    pin(port,1u<<pin_bit,state==LED_STATE_ON);
    if(state==LED_STATE_ON) led_status|=mask; else led_status&=~mask;
    if(before!=led_status) dirty=1;
}
void led_set_band(unsigned char band)
{
    uint8_t before_a=PORTA,before_j=PORTJ;
    if(band>=BAND_160M && band<=BAND_12M) PORTA|=1u<<(8u-band);
    else if(band==BAND_10M) PORTJ|=1u<<7;
    else if(band==BAND_60M) PORTA|=(1u<<6)|(1u<<5);
    else if(band==BAND_6M) { PORTA|=1u; PORTJ|=1u<<7; }
    if(PORTA!=before_a || PORTJ!=before_j) dirty=1;
}
void led_set_band_none(void)
{
    if(PORTA || (PORTJ&(1u<<7))) dirty=1;
    PORTA=0; PORTJ&=~(1u<<7);
}
void led_set_ptt(enum enum_led_ptt_state state)
{
    uint8_t next;
    switch(state) {
    case LED_STATE_PTT_ACTIVE: next=LED_PTT_STATUS_ACTIVE; break;
    case LED_STATE_PTT_INHIBIT: next=LED_PTT_STATUS_INHIBIT; break;
    case LED_STATE_PTT_OK: next=LED_PTT_STATUS_OK; break;
    default: return;
    }
    pin(&PORTC,1u<<LED_PTT_GREEN_BIT,state==LED_STATE_PTT_ACTIVE);
    pin(&PORTC,1u<<LED_PTT_RED_BIT,state==LED_STATE_PTT_INHIBIT);
    if(led_ptt_status!=next) dirty=1;
    led_ptt_status=next;
}
void led_set_tx_ant(unsigned char index,enum enum_led_state state)
{
    uint8_t i;
    if(index>4) return;
    for(i=1;i<=4;++i) if(!index || i==index)
        indicator(&PORTL,9u-2u*i,LED_STATUS_TX_ANT1+i-1u,state);
}
void led_set_rx_ant(unsigned char index,enum enum_led_state state)
{
    uint8_t i;
    if(index>4) return;
    for(i=1;i<=4;++i) if(!index || i==index)
        indicator(i<=2 ? &PORTH : &PORTB,i<=2 ? 2u*i+1u : 2u*i-2u,LED_STATUS_RX_ANT1+i-1u,state);
}
void led_set_error(enum enum_led_state s) { indicator(&PORTH,LED_ERROR_BIT,LED_STATUS_ERROR,s); }
void led_set_rotation_active(enum enum_led_state s) { indicator(&PORTC,LED_ROTATION_ACTIVE_BIT,LED_STATUS_ROTATING,s); }
void led_set_rotate(enum enum_led_state s) { indicator(&PORTC,LED_ROTATE_BIT,LED_STATUS_ROTATE,s); }
void led_set_txrx(enum enum_led_state s) { indicator(&PORTC,LED_TXRX_BIT,LED_STATUS_TXRX,s); }
void led_set_rxant(enum enum_led_state s) { indicator(&PORTD,LED_RXANT_BIT,LED_STATUS_RXANT,s); }
void led_set_aux(enum enum_led_state s) { indicator(&PORTC,LED_AUX_BIT,LED_STATUS_AUX,s); }
void led_set_submenu(enum enum_led_state s) { indicator(&PORTD,LED_SUBMENU_BIT,LED_STATUS_SUB,s); }
void led_set_menu(enum enum_led_state s) { indicator(&PORTK,LED_MENU_BIT,LED_STATUS_MENU,s); }
void led_set_all(enum enum_led_state s)
{
    led_set_rx_ant(0,s); led_set_tx_ant(0,s); led_set_error(s);
    led_set_rotation_active(s); led_set_rxant(s); led_set_txrx(s);
    led_set_rotate(s); led_set_aux(s); led_set_submenu(s); led_set_menu(s);
    led_set_ptt(s==LED_STATE_ON ? LED_STATE_PTT_ACTIVE : LED_STATE_PTT_OK);
    if(s==LED_STATE_OFF) led_set_band_none();
}
unsigned char led_status_changed(void) { return dirty; }
unsigned int led_get_status(void) { return led_status; }
unsigned char led_get_ptt_status(void) { return led_ptt_status; }
void led_status_clear(void) { dirty=0; }
