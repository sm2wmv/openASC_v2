/* SPDX-License-Identifier: GPL-3.0-or-later
 * WMV2, ATmega128, 14.7456 or 7.3728 MHz. USART1 and Timer2 have their own
 * boot vectors. Only short SPM command sequences mask interrupts.
 */
#include <avr/interrupt.h>
#include <avr/boot.h>
#include <avr/wdt.h>
#include "general_io_hold.h"
#include "general_io_transport.h"
#include "wmv_bus/bus_port.h"
#include "atomic.h"
#if !defined(__AVR_ATmega128__) || SPM_PAGESIZE != FW_PAGE || FLASHEND+1UL-FW_MB_BOOT != 8192UL
#error Invalid General IO flash layout
#endif
const uint8_t boot_tag[] __attribute__((section(".boottag"))) = {
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
    'M','S','0','1',
#endif
    'O','A','S','C',FW_VERSION,OPENASC_GENERAL_IO,'B','3'
};
wmv_bus bus_instance;
static gi_loader loader;

uint8_t flash_read(uint32_t address) { return pgm_read_byte_far(address); }

uint8_t flash_page(uint32_t address,const uint8_t *bytes)
{
    uint16_t i;
    if(address>=FW_MB_BOOT || address%FW_PAGE) return 0;
    eeprom_busy_wait();
    OPENASC_ATOMIC { boot_page_erase(address); }
    boot_spm_busy_wait();
    for(i=0;i<FW_PAGE;i+=2) {
        uint16_t word=bytes[i] | ((uint16_t)bytes[i+1]<<8);
        OPENASC_ATOMIC { boot_page_fill(address+i,word); }
    }
    OPENASC_ATOMIC { boot_page_write(address); }
    boot_spm_busy_wait();
    OPENASC_ATOMIC { boot_rww_enable(); }
    for(i=0;i<FW_PAGE;i++) if(flash_read(address+i)!=bytes[i]) return 0;
    return 1;
}

uint8_t bus_next_tx(uint8_t frame[WMV_FRAME_MAX])
{
    return gi_transport_tx(&bus_instance,frame);
}

static void launch_application(void) __attribute__((noreturn));
static void launch_application(void)
{
    cli(); TIMSK=0; TCCR2=0; UCSR1B=0;
    MCUCR=(1u<<IVCE); MCUCR=0;
    RAMPZ=0;
    __asm__ __volatile__("jmp 0");
    for(;;) {}
}

int main(void)
{
    uint8_t reset=MCUSR,request,address;
    wmv_update_scope id;
    wmv_message input,reply;
    cli(); MCUSR=0; wdt_disable();
    request=BOOT_MAIL[0]==GI_START && (reset&(1u<<WDRF));
    BOOT_MAIL[0]=0;
    /* All configured mains, reset, PTT and rotation drivers are active high.
     * Set output latches to their inactive levels before enabling drivers. */
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
    /* Match driver_unit_v2/init.c. PA0..6 are PTT inputs, not outputs. */
    PORTA=PORTB=PORTC=PORTG=0; PORTD=0x0c; PORTF=0x80;
    DDRA=0x80; DDRB=0xf0; DDRC=0xff; DDRD=0xf8;
    DDRE=0; DDRF=0x7f; DDRG=0x1c;
#elif defined(DEVICE_TYPE_ROTATOR_UNIT) || defined(DEVICE_TYPE_ROTATOR_UNIT_RS232)
#if !defined(CLOCK_FREQ_LOW) || BUS_BASE_ADDR != 10
#error Standard SJ2W and serial rotators require the 7.3728 MHz bus and base 10
#endif
    /* Both low-clock boards use PC0..3 and PD4..7 as active-high outputs.
     * With all latches clear the standard rotator has its brake applied. */
    PORTC=0; PORTD=0x0c;
    DDRC=0x0f; DDRD=0xf8;
#ifdef DEVICE_TYPE_ROTATOR_UNIT_RS232
    UCSR0B=0; PORTE=(1u<<PE1); /* Pull up idle controller TX, leave the DIP pins alone. */
#endif
#else
    PORTA=PORTC=PORTG=0; PORTD=0x0c;
    DDRA=DDRC=0xff; DDRB=0x07;
#if OPENASC_GENERAL_IO==FW_GENIO_PA
    DDRD=0xfb; DDRG=0x03;
#else
    DDRD=0x0b; DDRG=0;
#endif
#endif
    address=BUS_BASE_ADDR+((uint8_t)~(PINE>>2)&15u);
    if(!request && fw_bootable(OPENASC_GENERAL_IO)) launch_application();
    if(!gi_load_hold(&id,address,&loader.group) ||
       (!loader.group && id.target!=address) ||
       eeprom_read_byte(GI_ADMISSION)!=GI_START ||
       eeprom_read_byte(GI_RECORD+14)!=0xff ||
       (boot_lock_fuse_bits_get(GET_HIGH_FUSE_BITS)&7u) ||
       (boot_lock_fuse_bits_get(GET_LOCK_BITS)&0x0cu)!=0x0cu ||
       !gi_transport_start(&bus_instance,address,id.gateway)) {
        if(fw_bootable(OPENASC_GENERAL_IO)) launch_application();
        for(;;) {} /* Invalid application and no trusted session. Require ISP. */
    }
    /* A group hold stores the common scope in EEPROM. All directed
     * commands and every reply still use the physical DIP address. */
    id.target=address;
    MCUCR=(1u<<IVCE); MCUCR=(1u<<IVSEL);
    bus_port_init();
#ifdef CLOCK_FREQ_LOW
    /* 7.3728 MHz / (8 * 124) gives the same WMV slot clock. */
    TCNT2=0; OCR2=123; TIFR=1u<<OCF2; TIMSK=1u<<OCIE2;
    TCCR2=(1u<<WGM21)|(1u<<CS21);
#else
    TCNT2=0; OCR2=30; TIFR=1u<<OCF2; TIMSK=1u<<OCIE2;
    TCCR2=(1u<<WGM21)|(1u<<CS21)|(1u<<CS20);
#endif
    sei();
    for(;;) {
        uint8_t ready=0,result;
        OPENASC_ATOMIC {
            /* A missed master echo pauses traffic. Only a timeout or
             * stalled transmitter invalidates the partial transfer. */
            if((!bus_instance.master && !bus_instance.synchronized) ||
               (bus_instance.faults&WMV_FAULT_SYNC)) {
                loader.state=GI_WAIT;
                bus_instance.faults=0;
            }
            if(gi_transport_ready(&bus_instance)) {
                input=bus_instance.rx[0]; bus_instance.rx_count=0; ready=1;
            }
        }
        if(!ready) continue;
        result=gi_process(&loader,id,&input,&reply);
        if(result==GI_LAUNCH) {
            /* Only a verified loader may authorize APP_READY. An older
             * application can survive a reset between ENTER and BEGIN. */
            eeprom_write_byte(GI_ADMISSION,GI_DONE);
            if(eeprom_read_byte(GI_ADMISSION)==GI_DONE) {
                for(;;) {
                    OPENASC_ATOMIC {
                        if(gi_transport_can_launch(&bus_instance)) launch_application();
                    }
                }
            }
        }
        if(result==GI_REPLY) {
            OPENASC_ATOMIC {
                /* An already accepted operation can finish during our
                 * next SYNC. Hold the reply until RX confirms the echo. */
                if((bus_instance.synchronized || bus_instance.master) &&
                   !(bus_instance.faults&WMV_FAULT_SYNC)) {
                    bus_instance.tx[0]=reply; bus_instance.tx_count=1;
                }
            }
        }
    }
}
