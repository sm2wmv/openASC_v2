/* SPDX-License-Identifier: GPL-3.0-or-later
 * ATmega32 pickup B3. The four KiB boot section handles only admitted
 * follower traffic. One WMV page corresponds to two physical flash pages.
 */
#include "general_io_hold.h"
#if !FW_IS_PICKUP(OPENASC_GENERAL_IO) || FW_PAGE != 256
#error Select a pickup generation and calibration
#endif
#ifdef __AVR__
#include <avr/interrupt.h>
#include <avr/boot.h>
#include <avr/wdt.h>
#include <util/atomic.h>
#if (!defined(__AVR_ATmega32__) && !defined(__AVR_ATmega32A__)) || SPM_PAGESIZE != 128 || FLASHEND+1UL != FW_METER_BOOT+4096
#error Wrong pickup flash layout
#endif
#endif

#define MANIFEST (FW_METER_BOOT-FW_PAGE)
#define MODEL OPENASC_GENERAL_IO
static uint8_t page[FW_PAGE];
static uint8_t header[FW_HEADER]={'O','A','S','C',FW_VERSION,MODEL,FW_BUS_VERSION,0};
static uint8_t state,group,next_page,limit,address;
static wmv_update_scope owner;
static uint32_t pieces,previous_crc;

#ifdef __AVR__
const uint8_t boot_tag[8] __attribute__((section(".boottag"))) =
    {'O','A','S','C',FW_VERSION,MODEL,'B','3'};

static uint8_t read_byte(uint16_t a) { return pgm_read_byte(a); }
static uint8_t write_page(uint8_t n)
{
    uint16_t a=(uint16_t)n<<8;
    uint8_t *p=page,half=2;
    if(a>MANIFEST) return 0;
    eeprom_busy_wait();
    do {
        uint8_t i;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { boot_page_erase(a); }
        boot_spm_busy_wait();
        for(i=0;i<SPM_PAGESIZE;i+=2) {
            uint16_t word=p[i]|((uint16_t)p[i+1]<<8);
            ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { boot_page_fill(a+i,word); }
        }
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { boot_page_write(a); }
        boot_spm_busy_wait();
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { boot_rww_enable(); }
        for(i=0;i<SPM_PAGESIZE;i++) if(read_byte(a++)!=*p++) return 0;
    } while(--half);
    return 1;
}
#else
static uint8_t read_byte(uint16_t a);
static uint8_t write_page(uint8_t n);
#endif

/* CRC covers the fixed header, the exact byte count and no padding.
 * Require the group-capable marker of this particular calibration. */
static uint8_t verify(void)
{
    static const uint8_t marker[]=GW_GROUP_MAGIC;
    uint8_t match=0,found=0;
    uint16_t i,size=fw_get(header+8);
    uint32_t crc=~fw_crc(header,12);
    if(size<6 || size>MANIFEST || (size&1) || header[10] || header[11]) return 0;
    for(i=0;i<4;i++) page[i]=read_byte(i);
    if(!fw_reset_valid(page,size)) return 0;
    for(i=0;i<size;i++) {
        uint8_t b=read_byte(i);
        crc=fw_crc_byte(crc,b);
        match=b==marker[match] ? match+1 : b==marker[0];
        if(match==sizeof marker-1) {
            if(found || i+2>=size || read_byte(i+1)!=1 || read_byte(i+2)!=MODEL) return 0;
            found=1;
            match=0;
        }
    }
    return found && ~crc==fw_get(header+12);
}

static uint8_t bootable(void)
{
    uint8_t i;
    for(i=0;i<FW_HEADER;i++) page[i]=read_byte(MANIFEST+i);
    if(memcmp(page,header,8)) return 0;
    memcpy(header+8,page+8,8);
    return verify();
}

/* The serialized header and payload are contiguous for CRC16. */
typedef struct {
    uint8_t from,to,flags,cmd,len,data[WMV_PAYLOAD_MAX+3];
} Packet;
static Packet request,reply;

static uint32_t control_crc(const Packet *m)
{
    uint8_t b[14]={m->from,m->to,m->cmd};
    memcpy(b+3,m->data,m->len-4);
    return fw_crc(b,m->len-1);
}

static uint8_t image(uint8_t cmd,uint16_t words,uint32_t crc)
{
    uint16_t size=words*2;
    if(words<3 || words>MANIFEST/2) return FW_BAD_IMAGE;
    if(cmd==WMV_BEGIN_IMAGE) {
        if(state==GI_RECEIVING && !next_page && fw_get(header+8)==size &&
           fw_get(header+12)==crc) return FW_OK;
        state=GI_WAIT;
        memset(page,0xff,sizeof page);
        if(!write_page(MANIFEST/FW_PAGE)) return FW_WRITE_FAILED;
        fw_put(header+8,size);
        fw_put(header+12,crc);
        next_page=pieces=0;
        limit=(size+255)>>8;
        state=GI_RECEIVING;
        return FW_OK;
    }
    if(!state || next_page!=limit || fw_get(header+8)!=size || fw_get(header+12)!=crc)
        return FW_SEQUENCE;
    if(state==GI_VERIFIED) return FW_OK;
    state=GI_WAIT;
    if(!verify()) return FW_VERIFY_FAILED;
    memset(page,0xff,sizeof page);
    memcpy(page,header,FW_HEADER);
    if(!write_page(MANIFEST/FW_PAGE)) return FW_WRITE_FAILED;
    state=GI_VERIFIED;
    return FW_OK;
}

/* Return GI_REPLY only for a complete command from the recorded gateway.
 * Every command except group fragments and commits must be unicast. */
static uint8_t process(void)
{
    uint8_t cmd=request.cmd,n=request.len,*p=request.data,*r=reply.data;
    if(request.from!=owner.gateway || request.flags ||
       (request.to!=address && !(group && !request.to && (cmd==WMV_FRAGMENT || cmd==WMV_COMMIT_PAGE)))) return GI_IGNORE;
    reply.from=address; reply.to=owner.gateway;
    if(cmd==WMV_ENTER_BOOT || cmd==WMV_RUN_IMAGE) {
        if(n!=10 || p[0]!=FW_VERSION || p[1]!=MODEL || fw_get(p+2)!=owner.session ||
           control_crc(&request)!=fw_get(p+6)) return GI_IGNORE;
        if(cmd==WMV_RUN_IMAGE) return state==GI_VERIFIED && bootable() ? GI_LAUNCH : GI_IGNORE;
        reply.cmd=WMV_BOOT_READY; reply.len=10;
        memcpy(r,p,6); fw_put(r+6,control_crc(&reply));
        return GI_REPLY;
    }
    if(n<6 || fw_get(p)!=owner.session) return GI_IGNORE;
    memcpy(r,p,6);
    reply.len=15;
    if(cmd==WMV_BEGIN_IMAGE || cmd==WMV_FINISH_IMAGE) {
        if(n!=15 || p[4]!=MODEL || control_crc(&request)!=fw_get(p+11)) return GI_IGNORE;
        reply.cmd=WMV_IMAGE_RESULT;
        r[5]=cmd;
        r[6]=image(cmd,p[5]|((uint16_t)p[6]<<8),fw_get(p+7));
        memcpy(r+7,p+7,4);
        fw_put(r+11,control_crc(&reply));
        return GI_REPLY;
    }
    if(state!=GI_RECEIVING || p[5] || p[4]>=limit) return GI_IGNORE;
    if(cmd==WMV_FRAGMENT && n==15 && p[4]==next_page && p[6]<PIECES) {
        memcpy(page+p[6]*PIECE,p+7,PIECE);
        pieces|=UINT32_C(1)<<p[6];
    }
    if(cmd==WMV_COMMIT_PAGE && n==14 && fw_crc(p,10)==fw_get(p+10)) {
        uint32_t crc=fw_get(p+6),detail=crc;
        reply.cmd=WMV_PAGE_RESULT; r[6]=WRITTEN;
        if(p[4]!=next_page) {
            if(p[4]+1!=next_page || crc!=previous_crc) return GI_IGNORE;
        } else if(pieces!=UINT32_MAX) {
            r[6]=MISSING; detail=~pieces;
        } else if((detail=fw_crc(page,FW_PAGE))!=crc) {
            r[6]=BAD_CRC; pieces=0;
        } else if(!write_page(next_page)) {
            r[6]=WRITE_FAILED; state=GI_WAIT;
        } else {
            previous_crc=crc; ++next_page; pieces=0;
        }
        fw_put(r+7,detail);
        fw_put(r+11,fw_crc(r,11));
        return GI_REPLY;
    }
    return GI_IGNORE;
}

/* Interrupts remain live during SPM and image verification. The foreground
 * owns request from the ready edge until the response is queued on the UART.
 * Additional commands can be retried by the gateway. A slot removal or
 * timeout must invalidate the transaction even if a new SYNC arrives before
 * the foreground is free again. */
static Packet incoming;
static volatile uint8_t ready,synced,idle,slot,lost;
static uint8_t pos;
static uint16_t phase,age,round_end;
static uint16_t checksum;

static void receive(uint8_t b)
{
    uint8_t n=pos;
    idle=0;
    if(n<2) {
        pos=n && b==0xfc ? 2 : b==0xfe;
        checksum=0xffff;
        return;
    }
    if(n==255) return; /* Discard an oversized packet to the idle boundary. */
    if(n==6 && b>WMV_PAYLOAD_MAX) { pos=255; return; }
    if(n<7 || n<incoming.len+7) {
        ((uint8_t *)&incoming)[n-2]=b;
        checksum=wmv_crc_byte(checksum,b);
    } else if(n<incoming.len+9) {
        if(b!=(n==incoming.len+7 ? (uint8_t)checksum : (uint8_t)(checksum>>8))) { pos=255; return; }
    } else {
        pos=0;
        if(b!=0xfd || incoming.flags || !incoming.from) return;
        if(incoming.cmd==WMV_SYNC && !incoming.to && incoming.len==1 && incoming.from<incoming.data[0]) {
#ifdef __AVR__
            TCNT2=0; TIFR=_BV(OCF2);
#endif
            phase=age=slot=0;
            round_end=(uint16_t)incoming.data[0]*4;
            synced=address<incoming.data[0] && owner.gateway<incoming.data[0];
            if(!synced) lost=1;
        } else if(synced && !ready && incoming.from==owner.gateway &&
                  (incoming.to==address || !incoming.to)) {
            request=incoming;
            ready=1;
        }
        return;
    }
    ++pos;
}

static void tick(void)
{
    if(idle<5 && ++idle==5) pos=0;
    if(++age>=48000u) { synced=0; lost=1; }
    slot=phase==address*4u+1u || phase==address*4u+2u;
    phase=phase==round_end ? 0 : phase+1;
}

static uint8_t encode_reply(void)
{
    uint8_t *p=(uint8_t *)&reply,n=reply.len+5,i;
    uint16_t crc=0xffff;
    for(i=0;i<n;++i) crc=wmv_crc_byte(crc,p[i]);
    p[n++]=crc; p[n++]=crc>>8; p[n++]=0xfd;
    return n;
}

static uint8_t pending(void)
{
    if(lost) { state=GI_WAIT; ready=0; lost=0; }
    return ready;
}

#ifdef __AVR__
ISR(TIMER2_COMP_vect) { tick(); }
ISR(USART_RXC_vect)
{
    uint8_t s=UCSRA,b=UDR;
    if(s&(_BV(FE)|_BV(DOR)|_BV(PE))) { pos=255; idle=0; }
    else receive(b);
}

static void send(void)
{
    uint8_t *p=(uint8_t *)&reply,n=encode_reply(),i;
    while(!lost) {
        cli();
        if(synced && slot && idle>=5 && !(UCSRA&_BV(RXC))) {
            UDR=0xfe;
            sei();
            while(!(UCSRA&_BV(UDRE))) {}
            UDR=0xfc;
            for(i=0;i<n;++i) {
                while(!(UCSRA&_BV(UDRE))) {}
                UDR=p[i];
            }
            return;
        }
        sei();
    }
}

static void launch(void) __attribute__((noreturn));
static void launch(void)
{
    cli(); TIMSK=0; TCCR2=0; UCSRB=0;
    GICR=_BV(IVCE); GICR=0;
    __asm__ __volatile__("jmp 0");
    for(;;) {}
}

int main(void)
{
    uint8_t reset=MCUSR,request_boot;
    cli(); MCUSR=0; wdt_disable();
    request_boot=BOOT_MAIL[0]==GI_START && (reset&_BV(WDRF)); BOOT_MAIL[0]=0;
    address=BUS_BASE_ADDR+((uint8_t)~(PINC>>2)&15u);
    if(!request_boot && bootable()) launch();
    if(address<2 || !gi_load_hold(&owner,address,&group) || (!group && owner.target!=address) ||
       eeprom_read_byte(GI_ADMISSION)!=GI_START || eeprom_read_byte(GI_RECORD+14)!=0xff ||
       (boot_lock_fuse_bits_get(GET_HIGH_FUSE_BITS)&7u) ||
       (boot_lock_fuse_bits_get(GET_LOCK_BITS)&0x0cu)!=0x0cu) {
        if(bootable()) launch();
        for(;;) {}
    }
    GICR=_BV(IVCE); GICR=_BV(IVSEL);
    UBRRH=0; UBRRL=15; UCSRA=_BV(TXC); UCSRC=_BV(URSEL)|_BV(UCSZ1)|_BV(UCSZ0);
    UCSRB=_BV(RXEN)|_BV(TXEN)|_BV(RXCIE);
    OCR2=30; TIFR=_BV(OCF2); TIMSK=_BV(OCIE2); TCCR2=_BV(WGM21)|_BV(CS22);
    sei();
    for(;;) {
        if(pending()) {
            uint8_t result;
            __asm__ __volatile__("" ::: "memory");
            result=process();
            if(result==GI_LAUNCH && !lost) {
                eeprom_write_byte(GI_ADMISSION,GI_DONE);
                if(eeprom_read_byte(GI_ADMISSION)==GI_DONE) launch();
            } else if(result==GI_REPLY) send();
            ready=0;
        }
    }
}
#endif
