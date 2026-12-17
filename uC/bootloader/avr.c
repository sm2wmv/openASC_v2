/* SPDX-License-Identifier: GPL-3.0-or-later
 * Polled, interrupt-free AVR boot sections. USART1 is the panel USB port.
 * USART0 is the private 57600 baud inter-board link on both boards.
 */
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/boot.h>
#include "handoff.h"
#include "loader.h"
#include "update.h"

#if SPM_PAGESIZE != FW_PAGE || FLASHEND+1UL-BOOT_START != 8192UL
#error Unexpected flash layout
#endif

const uint8_t boot_tag[8] __attribute__((section(".boottag"))) =
    {'O','A','S','C',FW_VERSION,BOARD,'B','L'};
uint8_t flash_read(uint32_t address) { return pgm_read_byte_far(address); }

uint8_t flash_page(uint32_t address,const uint8_t *bytes)
{
    uint16_t i;
    if(address>=BOOT_START || address%FW_PAGE) return 0;
    eeprom_busy_wait();
    boot_page_erase(address);
    boot_spm_busy_wait();
    for(i=0;i<FW_PAGE;i+=2) {
        uint16_t word=bytes[i] | ((uint16_t)bytes[i+1]<<8);
        boot_page_fill(address+i,word);
    }
    boot_page_write(address);
    boot_spm_busy_wait();
    boot_rww_enable();
    for(i=0;i<FW_PAGE;i++) if(flash_read(address+i)!=bytes[i]) return 0;
    return 1;
}

static void io_init(void)
{
#if BOARD == FW_FRONT
    /* No radio, amplifier or TX-active drive. Keep bus TX idle. */
    PORTE=(1u<<1)|(1u<<0); DDRE=(1u<<2);
    PORTG=0; DDRG=(1u<<5);
    PORTJ=0; DDRJ=(1u<<3);
    PORTH=(1u<<1); DDRH=(1u<<1);
    PORTB=1; DDRB=1; PORTC=(1u<<1); DDRC=3;
    UCSR1B=0; UCSR1A=(1u<<TXC1); UBRR1H=0; UBRR1L=7;
    UCSR1C=(1u<<UCSZ11)|(1u<<UCSZ10);
    UCSR1B=(1u<<RXEN1)|(1u<<TXEN1);
#else
    PORTB|=(1u<<7); DDRB|=(1u<<7);
    PORTC=0; DDRC=0xff; PORTA=(1u<<3); DDRA=0xf7;
    PORTF=0; DDRF=0x30;
#endif
    UCSR0B=0; UCSR0A=(1u<<TXC0); UBRR0H=0; UBRR0L=15;
    UCSR0C=(1u<<UCSZ01)|(1u<<UCSZ00);
    UCSR0B=(1u<<RXEN0)|(1u<<TXEN0);
    TCCR1A=0; TCCR1B=(1u<<CS12)|(1u<<CS10); /* 14,400 ticks/sec */
}

void launch(uint8_t setup)
{
    UCSR0B=0;
#if BOARD == FW_FRONT
    UCSR1B=0;
    /* Leave setup selected after an upgrade so the other board can follow. */
    BOOT_MAIL[0]=setup ? BOOT_SETUP : 0;
    PORTC=0;
#else
    (void)setup;
#endif
    TCCR1B=0; TCNT1=0; RAMPZ=0;
    __asm__ __volatile__("jmp 0");
    for(;;) {}
}

/* All reads have one deadline for the entire frame, even with noisy input. */
uint8_t read_byte(uint8_t usb,uint16_t start,uint16_t ticks,uint8_t *out)
{
    while((uint16_t)(TCNT1-start)<ticks) {
        uint8_t status=usb ? UCSR1A : UCSR0A;
        if(status&(1u<<RXC0)) {
            *out=usb ? UDR1 : UDR0;
            return !(status&((1u<<FE0)|(1u<<DOR0)|(1u<<UPE0)));
        }
    }
    return 0;
}
void send_bytes(uint8_t usb,const uint8_t *p,uint8_t n)
{
    while(n--) {
        if(usb) {
            while(!(UCSR1A&(1u<<UDRE1))) {}
            UCSR1A=(1u<<TXC1); UDR1=*p++;
        } else {
            while(!(UCSR0A&(1u<<UDRE0))) {}
            UCSR0A=(1u<<TXC0); UDR0=*p++;
        }
    }
    if(usb) { while(!(UCSR1A&(1u<<TXC1))) {} }
    else { while(!(UCSR0A&(1u<<TXC0))) {} }
}
void discard_internal_input(void)
{
    /* A whole beacon or keyboard message may have arrived while waiting
     * for the next USB request. Drain the small UART FIFO including DOR. */
    while(UCSR0A&(1u<<RXC0)) (void)UDR0;
}

uint16_t clock_ticks(void) { return TCNT1; }
uint8_t programming_allowed(void)
{
    /* BOOTRST and both BOOTSZ bits must be programmed. The boot section
     * needs read/write access to the application. */
    return !(boot_lock_fuse_bits_get(GET_HIGH_FUSE_BITS)&7u) &&
           (boot_lock_fuse_bits_get(GET_LOCK_BITS)&0x0cu)==0x0cu;
}

int main(void)
{
    uint8_t reset=MCUSR,i,hello[FW_REQUEST]={0};
    cli(); MCUSR=0; wdt_disable();
    io_init();
    if(BOOT_MAIL[0]==BOOT_REQUEST &&
       (BOARD==FW_FRONT ? (reset&(1u<<WDRF))!=0 : reset==0)) {
        for(i=0;i<FW_REQUEST;i++) hello[i]=BOOT_MAIL[i+1];
    }
    BOOT_MAIL[0]=0;
    run_loader(hello);
}
