/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static uint8_t ee[4096],mail[16];
uint8_t PORTA,PORTB,PORTC,PORTD,PORTF,PORTG,PINA,PINF;
#define E2END ((uintptr_t)(ee+4095))
#define RAMEND ((uintptr_t)(mail+15))
#define FLASHEND 0x1ffffUL
#define pgm_read_byte_far(p) ((void)(p),0)
uint8_t bus_get_address(void) { return 12; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,src,n); }
static void eeprom_write_block(const void *src,void *dst,size_t n) { memcpy(dst,src,n); }
#include "driver_unit_v2/update_state.c"

/* Run the application release paths against the real driver and EEPROM
 * snapshot as a bystander while a different board is the update target. */
#define cli() ((void)0)
#define wdt_enable(timeout) assert(0)
#include "bootloader/general_io_app.c"
uint8_t EECR;
wmv_bus bus_instance;
uint8_t eeprom_is_ready(void) { return 1; }
uint8_t eeprom_read_byte(const uint8_t *p) { return *p; }
void eeprom_write_byte(uint8_t *p,uint8_t v) { *p=v; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_is_master(void) { return 0; }
uint8_t bus_tx_idle(void) { return 1; }
uint8_t bus_check_critical_cmd_state(void) { return 0; }
static uint8_t response;
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t command,
                              uint8_t length,const uint8_t *data)
{
    assert(from==12 && to==4 && !flags && length==10 && data[1]==11);
    response=command;
    return WMV_OK;
}
static void reset_driver(void)
{
    driver_hold_end();
    driver_control_init();
    initialized=reported=announced=restoring=fault=0;
    memset(&scope,0,sizeof scope);
    memset(&released,0,sizeof released);
    assert(wmv_init(&bus_instance,12,0,25));
    bus_instance.synchronized=1;
    gi_app_poll(NULL);
}
static void broadcast(wmv_update_scope id,uint8_t command,uint8_t expected)
{
    wmv_message m={0};
    wmv_control(&m,id,0,command,id.target);
    response=0;
    assert(gi_app_poll(&m) && response==expected);
}
static void release_after_reset(uint8_t command)
{
    wmv_update_scope id={0x10000u+command,4,11};
    driver_status_struct wanted;
    reset_driver();
    activate_output(6,1,0x16);
    wanted=driver_status;
    broadcast(id,WMV_HOLD_ALL,WMV_HELD);
    if(command==WMV_RELEASE_ALL) broadcast(id,WMV_RESTORE,WMV_REPLAYED);
    reset_driver();
    assert(driver_frozen && !driver_status.driver_output_state);
    broadcast(id,command,0);
    assert(driver_frozen && !memcmp(&driver_status,&wanted,sizeof wanted));
    driver_hold_tick(199);
    broadcast(id,command,0);
    driver_hold_tick(1);
    broadcast(id,command,WMV_RELEASED);
    assert(!driver_frozen && !bus_instance.hold.session);
    assert(!memcmp(&driver_status,&wanted,sizeof wanted));
    reset_driver();
    assert(!driver_frozen && !driver_status.driver_output_state);
}

int main(void)
{
    wmv_update_scope id={0x1234,4,12},stale={0x1235,4,12};
    driver_status_struct original;
    uint8_t out[5];
    memset(ee,0xff,sizeof ee);
    PINF=0x80;
    driver_control_init();
    activate_output(6,1,0x16);
    activate_output(4,20,0x18);
    driver_status.driver_output_owner_rx_comb[0]=6;
    driver_status.driver_output_state_rx_comb=1;
    driver_status.driver_output_owner_tx_comb[1]=6;
    driver_status.driver_output_state_tx_comb=2;
    driver_status.ptt_interlock_input[0]=6;
    driver_status.txrx_mode_enabled[0]=6;
    original=driver_status;
    out[0]=PORTA; out[1]=PORTB; out[2]=PORTC; out[3]=PORTD; out[4]=PORTG;
    assert(driver_hold_capture(id));
    driver_poll_ptt(0x40);
    assert(ptt_status_current && !memcmp(&original,&driver_status,sizeof original));
    driver_hold_end();
    driver_control_init();
    driver_hold_resume();
    assert(!(PORTA|PORTB|PORTC|PORTD|PORTG));
    assert(!driver_hold_restore(stale));
    ee[4096-17]^=1;
    assert(!driver_hold_restore(id));
    ee[4096-17]^=1;
    PINF=0;
    assert(!driver_hold_restore(id));
    PINF=0x80;
    driver_poll_ptt(0x40);
    assert(!driver_hold_restore(id) && !(PORTA|PORTB|PORTC|PORTD|PORTG));
    driver_poll_ptt(0);
    assert(!driver_hold_restore(id));
    driver_hold_tick(199);
    assert(!driver_hold_restore(id));
    driver_hold_tick(1);
    assert(driver_hold_restore(id));
    assert(!memcmp(&original,&driver_status,sizeof original));
    assert(PORTA==out[0] && PORTB==out[1] && PORTC==out[2] && PORTD==out[3] && PORTG==out[4]);
    driver_hold_end();
    driver_poll_ptt(0x40);
    assert(driver_status.driver_output_state==((1ul<<19)|2));
    driver_poll_ptt(0);
    assert(driver_status.driver_output_state==original.driver_output_state);
    release_after_reset(WMV_CANCEL_HOLD);
    release_after_reset(WMV_RELEASE_ALL);
    puts("Driver V2: snapshot identity, damaged EEPROM, PTT gating, owners, TX/RX banks and 200 ms settling passed");
    return 0;
}
