/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the actual General I/O application handler across resets. The
 * serial queue and hold filter are real. Mock only hardware and motion.
 */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include <avr/eeprom.h>
#include "wmv_bus/bus_port.h"
#include "bootloader/protocol.h"

static uint8_t ee[16],mail[16],loader_tag[8]={'O','A','S','C',1,OPENASC_GENERAL_IO,'B','2'};
static uint8_t stopped,idle;
static jmp_buf watchdog;
static uint32_t nonce=1234;
uint8_t EECR;
#define E2END ((uintptr_t)(ee+15))
#define RAMEND ((uintptr_t)(mail+15))
#define FLASHEND 0x1ffffUL
static uint8_t manifest[16]={'O','A','S','C',1,OPENASC_GENERAL_IO,FW_BUS_VERSION,0,0x04,0x01,0,0,1,2,3,4};
static uint8_t read_program(uint32_t p)
{
    if(p>=FLASHEND-7 && p<=FLASHEND) return loader_tag[p-(FLASHEND-7)];
    assert(p>=0x1df00 && p<0x1df10);
    return manifest[p-0x1df00];
}
#define pgm_read_byte_far(p) read_program(p)
#define cli() ((void)0)
#define wdt_enable(timeout) longjmp(watchdog,1)
#define _ROTATOR_H_
static void rotator_hold_begin(void) { stopped=1; }
static uint8_t rotator_hold_ready(void) { return stopped && idle; }
static uint8_t rotator_hold_end(void) { assert(idle); stopped=0; return 1; }
void bus_port_init(void) {}
void bus_port_poll(void) {}
uint8_t eeprom_is_ready(void) { return !EECR; }
uint8_t eeprom_read_byte(const uint8_t *p) { assert(p>=ee && p<ee+16); return *p; }
void eeprom_write_byte(uint8_t *p,uint8_t v) { assert(p>=ee && p<ee+16); *p=v; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,src,n); }
static void eeprom_write_block(const void *src,void *dst,size_t n) { memcpy(dst,src,n); }

#include "bootloader/general_io_app.c"

static void reset(void)
{
    initialized=reported=announced=restoring=fault=stopped=0;
    memset(&scope,0,sizeof scope);
    memset(&released,0,sizeof released);
    memset(&bus_instance,0,sizeof bus_instance);
    bus_set_address(12);
    bus_set_device_count(25);
    bus_instance.synchronized=1;
    gi_app_poll(NULL);
}

static void command(uint8_t cmd,uint8_t expect)
{
    wmv_message m={0};
    uint8_t directed=cmd==WMV_ENTER_BOOT || cmd==WMV_RUN_IMAGE || cmd==WMV_IDENTIFY;
    m.from_addr=4; m.to_addr=directed ? 12 : 0; m.cmd=cmd; m.length=10;
    m.data[0]=1; m.data[1]=directed ? OPENASC_GENERAL_IO : 12;
    fw_put(m.data+2,nonce); fw_put(m.data+6,gi_crc(&m));
    assert(gi_app_poll(&m));
    assert(bus_instance.tx_count==(expect!=0));
    if(expect) {
        const wmv_message *sent=&bus_instance.tx[bus_instance.tx_head];
        assert(sent->cmd==expect && sent->to_addr==4 && sent->from_addr==12);
        if(expect==WMV_APP_READY) {
            assert(sent->length==15 && sent->data[4]==OPENASC_GENERAL_IO && sent->data[5]==130);
            assert(fw_get(sent->data+7)==0x04030201 && fw_get(sent->data+11)==gi_crc(sent));
        } else assert(gi_control_valid(sent));
        bus_instance.tx_count=0;
    }
}

int main(void)
{
    wmv_message ordinary={0};
    memset(ee,0xff,sizeof ee);
    reset();
    command(WMV_CANCEL_HOLD,WMV_RELEASED); /* Missed HOLD, no state to undo. */
    assert(!stopped && ee[0]==0xff);
    EECR=1u<<EERIE;
    assert(!gi_app_poll(&ordinary));
    command(WMV_HOLD_ALL,0);
    assert(!stopped && ee[0]==0xff);
    EECR=0;
    command(WMV_HOLD_ALL,0);
    assert(stopped && ee[0]==GI_MARK && gi_app_poll(&ordinary));
    command(WMV_ENTER_BOOT,0);
    idle=1;
    command(WMV_HOLD_ALL,WMV_HELD);
    reset();
    idle=0;
    command(WMV_CANCEL_HOLD,0);
    assert(stopped && ee[0]==GI_MARK);
    idle=1;
    command(WMV_CANCEL_HOLD,WMV_RELEASED);
    assert(!stopped && ee[14]==GI_RELEASED && !bus_instance.hold.session);
    reset();
    command(WMV_CANCEL_HOLD,WMV_RELEASED);
    command(WMV_HOLD_ALL,0); /* A delayed HOLD cannot undo a cancellation. */
    assert(!stopped);
    ++nonce;
    command(WMV_HOLD_ALL,WMV_HELD);
    command(WMV_IDENTIFY,WMV_IDENTIFIED);
    bus_instance.master=1;
    command(WMV_ENTER_BOOT,0);
    bus_instance.master=0;
    loader_tag[5]=FW_MOTHERBOARD;
    command(WMV_ENTER_BOOT,0);
    loader_tag[5]=OPENASC_GENERAL_IO;
    if(!setjmp(watchdog)) { command(WMV_ENTER_BOOT,0); assert(0); }
    assert(mail[0]==GI_START && ee[13]==GI_START);

    /* A reset before the first erase can still boot the old application. */
    reset();
    assert(stopped && bus_instance.hold.session==nonce);
    command(WMV_RUN_IMAGE,0);
    command(WMV_RESTORE,0);
    command(WMV_CANCEL_HOLD,0);
    command(WMV_RELEASE_ALL,0);
    assert(stopped && ee[0]==GI_MARK);

    ee[13]=GI_DONE; /* Committed in the boot section after verified RUN. */
    reset();
    command(WMV_RESTORE,0);
    manifest[5]=FW_MOTHERBOARD;
    command(WMV_RUN_IMAGE,0);
    reset();
    command(WMV_RESTORE,0);
    manifest[5]=OPENASC_GENERAL_IO;
    command(WMV_RUN_IMAGE,WMV_APP_READY);
    reset();
    command(WMV_RELEASE_ALL,0);
    command(WMV_RESTORE,WMV_REPLAYED);
    reset();
    command(WMV_CANCEL_HOLD,0);
    assert(stopped && restoring && bus_instance.hold.session==nonce);
    command(WMV_RESTORE,WMV_REPLAYED);
    reset();
    command(WMV_RELEASE_ALL,WMV_RELEASED);
    reset();
    command(WMV_RELEASE_ALL,WMV_RELEASED);
    command(WMV_HOLD_ALL,0);
    assert(!stopped && ee[14]==GI_RELEASED && !bus_instance.hold.session);

    ++nonce;
    command(WMV_HOLD_ALL,WMV_HELD);
    ee[14]^=1;
    reset();
    assert(stopped && fault && gi_app_poll(&ordinary));
    command(WMV_CANCEL_HOLD,0);
    ee[14]^=1;
    ee[8]^=1;
    reset();
    assert(stopped && fault && gi_app_poll(&ordinary));
    command(WMV_RELEASE_ALL,0);
    assert(stopped);
    puts("General IO application: admission, watchdog, premature restart, verified release and damaged hold passed");
    return 0;
}
