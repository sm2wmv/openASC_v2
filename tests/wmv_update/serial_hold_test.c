/* SPDX-License-Identifier: GPL-3.0-or-later
 * Real gateway and serial adapter, including controller parsing, hold and
 * discovery. Simulate the controller, EEPROM and watchdog on the host. */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <avr/io.h>
#include <avr/eeprom.h>
#include "wmv_bus/bus_port.h"
#include "front_panel/gateway.h"

enum { PANEL=4, ADAPTER=12, SLOTS=25 };
static uint8_t ee[16],mail[16];
static jmp_buf watchdog;
static const uint8_t tag[8]={'O','A','S','C',1,OPENASC_GENERAL_IO,'B','3'};
static const uint8_t header[16]={'O','A','S','C',1,OPENASC_GENERAL_IO,FW_BUS_VERSION,0,4,1};
#define E2END ((uintptr_t)(ee+15))
#define RAMEND ((uintptr_t)(mail+15))
#define FLASHEND 0x1ffffUL
#define pgm_read_byte_far(p) ((p)>=FLASHEND-7 ? tag[(p)-(FLASHEND-7)] : header[(p)-(FW_MB_BOOT-FW_PAGE)])
#define cli() ((void)0)
#define sei() ((void)0)
#define wdt_reset() ((void)0)
#define wdt_enable(timeout) longjmp(watchdog,1)
uint8_t EECR,UCSR0A,UCSR0B,UCSR0C,UDR0,UBRR0H,UBRR0L,PINE;
void USART0_UDRE_vect(void);
void USART0_RX_vect(void);
void init_ports(void) {}
void init_timer_0(void) {}
void init_timer_2(void) {}
void delay_ms(uint8_t ms) { (void)ms; }
void bus_maintenance_init(void) {}
void bus_maintenance_tick(void) {}
uint16_t bus_maintenance_poll(uint8_t device) { (void)device; return 0; }
void bus_port_init(void) {}
void bus_port_poll(void) {}
uint8_t eeprom_is_ready(void) { return 1; }
uint8_t eeprom_read_byte(const uint8_t *p) { assert(p>=ee && p<ee+16); return *p; }
void eeprom_write_byte(uint8_t *p,uint8_t v) { assert(p>=ee && p<ee+16); *p=v; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,src,n); }
static void eeprom_write_block(const void *src,void *dst,size_t n) { memcpy(dst,src,n); }

#define main firmware_main
#include "rotator_rs232/main.c"
#undef main
#include "bootloader/general_io_app.c"
#include "wmv_bus/discovery.c"

static gw_state panel;
static gw_record stored;
static uint32_t now,nonce=1234;
static uint8_t online,stopped;
uint8_t gw_persist(const gw_record *r) { stored=*r; return 1; }
uint8_t gw_local_safe(void) { return 1; }
uint8_t gw_idle(void) { return 1; }
uint8_t gw_unlisted(const uint8_t *p,uint8_t n) { (void)p; (void)n; return 0; }
uint8_t gw_send(const wmv_message *m)
{
    assert(m->from_addr==PANEL && (!m->to_addr || m->to_addr==ADAPTER));
    return bus_add_rx_message(PANEL,m->to_addr,m->flags,m->cmd,m->length,m->data)==WMV_OK;
}

static void restart(void)
{
    memset(&panel,0,sizeof panel); panel.saved=stored;
    memset(&scope,0,sizeof scope); memset(&released,0,sizeof released);
    initialized=reported=announced=restoring=fault=group_member=0;
    memset(&bus_instance,0,sizeof bus_instance);
    bus_set_address(ADAPTER); bus_set_device_count(SLOTS);
    bus_instance.synchronized=1;
    held=awaiting_reply=confirmations=parser.count=0;
    pending_heading=pending_stop=have_heading=have_target=0;
    sample_age=UINT16_MAX; report_ms=poll_ms=1000;
    usart0_init(47); gi_app_poll(NULL);
}

static uint8_t request(uint8_t kind)
{
    uint8_t p[22]={FW_BUS_VERSION,kind},reply[GW_REPLY],n=kind==GW_POLL ? 6 : 18;
    fw_put(p+2,nonce); p[6]=ADAPTER; p[7]=OPENASC_GENERAL_IO;
    fw_put(p+8,15000); fw_put(p+12,0xdeadbeef);
    p[16]=PANEL; p[17]=ADAPTER;
    fw_put(p+n,fw_crc(p,n));
    gw_request(&panel,PANEL,SLOTS,now,p,n+4,reply);
    return reply[13];
}

static void controller(void)
{
    const uint8_t spid[]={87,3,6,5,32},prosistel[]="\002A,?,025,R\r",green[]="005;";
    const uint8_t *reply=ROTATOR==ROTOR_SPID ? spid : ROTATOR==ROTOR_PROSISTEL ? prosistel : green;
    uint8_t length=ROTATOR==ROTOR_SPID ? 5 : ROTATOR==ROTOR_PROSISTEL ? 11 : 4;
    uint8_t bytes[ROTOR_FRAME_MAX],expected[ROTOR_FRAME_MAX],n=0;
    while(UCSR0B&(1<<UDRIE0)) {
        assert(n<sizeof bytes); USART0_UDRE_vect(); bytes[n++]=UDR0;
    }
    if(!n) return;
    UCSR0A=(1<<TXC0);
    if(n==rotor_encode(ROTATOR,ROTOR_STOP,0,PROSISTEL_OFFSET,expected) && !memcmp(bytes,expected,n)) {
        stopped=online;
        return;
    }
    assert(n==rotor_encode(ROTATOR,ROTOR_QUERY,0,PROSISTEL_OFFSET,expected) && !memcmp(bytes,expected,n));
    if(online && stopped) for(uint8_t i=0;i<length;i++) { UDR0=reply[i]; USART0_RX_vect(); }
}

static void run_until_failure(void)
{
    uint32_t start=now;
    while(panel.phase!=GW_FAILED) {
        now+=10;
        assert(now-start<40000 && request(GW_POLL)==GW_OK);
        gw_poll(&panel,now,SLOTS); service(10); controller();
        while(bus_instance.tx_count) {
            wmv_message rx=bus_instance.tx[bus_instance.tx_head];
            assert(wmv_cancel_tx_head(&bus_instance));
            gw_receive(&panel,&rx,now);
        }
    }
}

static void recover(uint8_t cold)
{
    memset(ee,0xff,sizeof ee); memset(&stored,0,sizeof stored);
    online=stopped=0; ++nonce; restart();
    assert(request(GW_OPEN)==GW_ISOLATION_REQUIRED);
    assert(request(GW_OPEN_ISOLATED)==GW_OK);
    run_until_failure(); /* No controller during HOLD or CANCEL. */
    assert(held && panel.error==GW_TIMEOUT && stored.checkpoint==GW_CANCELLING);
    assert(ee[0]==GI_MARK && ee[13]==0xff);
    if(cold) restart();
    online=1;
    assert(request(GW_OPEN_ISOLATED)==GW_OK && panel.phase==GW_CANCEL);
    run_until_failure(); /* Original transfer cancelled, station released. */
    assert(stopped && !held && !fault && ee[14]==GI_RELEASED);
    assert(panel.error==GW_INTERRUPTED && stored.checkpoint==GW_CLEAR);
    assert(!pending_heading && !have_target);
}

int main(void)
{
    recover(0); recover(1);
    /* A fresh transaction can now enter boot with live feedback. */
    ++nonce; stopped=0;
    assert(request(GW_OPEN_ISOLATED)==GW_OK);
    if(!setjmp(watchdog)) { run_until_failure(); assert(0); }
    assert(stopped && held && mail[0]==GI_START && ee[13]==GI_START && stored.checkpoint==GW_ARMED);
    printf("Serial adapter %d: isolation, timeout, warm/cold cancellation recovery and boot entry passed\n",ROTATOR);
    return 0;
}
