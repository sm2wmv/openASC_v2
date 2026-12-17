/* SPDX-License-Identifier: GPL-3.0-or-later
 * Replay an entire successful Configurator exchange through the production
 * front loader. The first HELLO arrives via the watchdog mailbox. Remaining
 * bytes must pass its USB parser and, for the motherboard, the private link.
 */
#include "../../../uC/bootloader/loader.h"
#include "../../../uC/bootloader/link.h"
#include "../../../uC/bootloader/update.h"
#include <setjmp.h>

static jmp_buf done;
static const uint8_t *input,*expected;
static uint32_t remaining,expected_size;
static uint8_t private_reply[5+FW_REPLY],pos;
static fw_update motherboard;
extern void swap_simulated_boards(void);

uint16_t clock_ticks(void) { return 0; }
uint8_t programming_allowed(void) { return 1; }
void discard_internal_input(void) { pos=sizeof private_reply; }
void launch(uint8_t setup)
{
    longjmp(done,setup && !remaining && !expected_size ? 1 : 2);
}
uint8_t read_byte(uint8_t usb,uint16_t start,uint16_t ticks,uint8_t *out)
{
    (void)start; (void)ticks;
    if(usb) {
        if(!remaining) longjmp(done,2);
        --remaining; *out=*input++;
    } else {
        if(pos>=sizeof private_reply) return 0;
        *out=private_reply[pos++];
    }
    return 1;
}
void send_bytes(uint8_t usb,const uint8_t *p,uint8_t n)
{
    if(usb) {
        if(n>expected_size || memcmp(expected,p,n)) longjmp(done,2);
        expected+=n; expected_size-=n;
    } else {
        uint8_t packet[FW_MAX],length=fw_link_decode(packet,p,n),status;
        if(!length || packet[5]!=FW_MOTHERBOARD) longjmp(done,2);
        swap_simulated_boards();
        status=fw_process(&motherboard,FW_MOTHERBOARD,packet,length);
        swap_simulated_boards();
        private_reply[0]=private_reply[1]=0xfe;
        private_reply[2]=FW_COMMAND; private_reply[3]=FW_REPLY;
        fw_reply(private_reply+4,packet,length,status);
        private_reply[4+FW_REPLY]=0xfd; pos=0;
    }
}
int replay_usb(const uint8_t *frames,uint32_t size,const uint8_t *replies,uint32_t bytes)
{
    if(size<FW_REQUEST+5 || frames[0]!=0xfe || frames[1]!=0xfe ||
       frames[2]!=FW_COMMAND || frames[3]!=FW_REQUEST || frames[4+FW_REQUEST]!=0xfd ||
       !fw_hello(frames+4,FW_REQUEST)) return 0;
    memset(&motherboard,0,sizeof motherboard);
    input=frames+5+FW_REQUEST; remaining=size-5-FW_REQUEST;
    expected=replies; expected_size=bytes;
    switch(setjmp(done)) {
    case 0: run_loader(frames+4);
    case 1: return 1;
    default: return 0;
    }
}
