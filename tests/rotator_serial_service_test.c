#include <assert.h>
#include <stdio.h>
#include <string.h>
#define cli() ((void)0)
#define sei() ((void)0)
#define wdt_enable(x) ((void)0)
#define wdt_reset() ((void)0)
#define main firmware_main
#include "../uC/rotator_rs232/main.c"
#undef main
uint8_t UCSR0A,UCSR0B,UCSR0C,UDR0,UBRR0H,UBRR0L,PINE;
void USART0_UDRE_vect(void);
void USART0_RX_vect(void);
static unsigned reports;
static uint8_t last_report[7];
void init_ports(void) {}
void init_timer_0(void) {}
void init_timer_2(void) {}
void delay_ms(uint8_t ms) { (void)ms; }
void bus_init(void) {}
void bus_set_address(uint8_t address) { (void)address; }
uint8_t bus_get_address(void) { return 12; }
void bus_set_is_master(uint8_t master,uint8_t count) { (void)master; (void)count; }
void bus_maintenance_init(void) {}
void bus_maintenance_tick(void) {}
uint16_t bus_maintenance_poll(uint8_t device) { (void)device; return 0; }
uint8_t bus_check_rx_status(BUS_MESSAGE *message) { (void)message; return 0; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_available(void) { return 1; }
void bus_ping_new_stamp(uint8_t from,uint8_t type,uint8_t length,uint8_t *data) { (void)from; (void)type; (void)length; (void)data; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t n,const uint8_t *data)
{
    assert(from==12 && !to && !flags && cmd==BUS_CMD_ROTATOR_STATUS_UPDATE && n==7);
    memcpy(last_report,data,7); ++reports; return WMV_OK;
}
static void check_frame(RotorCommand command,uint16_t heading)
{
    uint8_t expected[ROTOR_FRAME_MAX];
    unsigned n=rotor_encode(ROTATOR,command,heading,PROSISTEL_OFFSET,expected),i=0;
    while(UCSR0B&(1<<UDRIE0)) { assert(i<n); USART0_UDRE_vect(); assert(UDR0==expected[i++]); }
    assert(i==n);
}
static void receive(const uint8_t *bytes,unsigned n)
{
    while(n--) { UCSR0A=0; UDR0=*bytes++; USART0_RX_vect(); }
}
int main(void)
{
    BUS_MESSAGE command={0};
    const uint8_t spid[]={87,3,6,5,32};
    unsigned i;
    usart0_init(47); service(0); check_frame(ROTOR_QUERY,0);
    for(i=0;i<2000;++i) service(0);
    assert(!(UCSR0B&(1<<UDRIE0)) && !reports); /* No fabricated heading or repeated same-tick query. */
    service(999); assert(!(UCSR0B&(1<<UDRIE0)));
    service(1); /* Query is now in flight. */
    command.to_addr=12; command.cmd=BUS_CMD_ROTATOR_SET_ANGLE; command.length=3; command.data[2]=5;
    bus_parse(&command); service(0); assert(pending_heading);
    command.cmd=BUS_CMD_ROTATOR_STOP; command.length=1; bus_parse(&command); service(0);
    check_frame(ROTOR_QUERY,0); assert(pending_stop && !pending_heading);
    service(0); check_frame(ROTOR_STOP,0); service(0); assert(!(UCSR0B&(1<<UDRIE0)));
    command.cmd=BUS_CMD_ROTATOR_SET_ANGLE; command.length=2; bus_parse(&command); assert(!pending_heading);
    command.length=3; command.to_addr=0; bus_parse(&command); assert(!pending_heading);
    command.to_addr=12; command.data[0]=1; bus_parse(&command); assert(!pending_heading);
    command.data[0]=0; bus_parse(&command); service(0); check_frame(ROTOR_HEADING,5);
    if(ROTATOR==ROTOR_SPID) receive(spid,5);
    else if(ROTATOR==ROTOR_PROSISTEL) receive((const uint8_t *)"\002A,?,025,R\r",11);
    else receive((const uint8_t *)"005;",4);
    service(0); assert(reports==1 && current_heading==5 && last_report[0]==DEVICE_ID_ROTATOR_UNIT && last_report[3]==5);
    for(i=0;i<40;++i) { UDR0='x'; UCSR0A=0; USART0_RX_vect(); }
    service(0); assert(current_heading==5 && parser.count==0); /* RX overflow clears partial input. */
    service(3000); assert(reports==1); /* Stale readings are no longer broadcast as current. */
#ifdef WMV_UPDATE_PROTOTYPE
    bus_parse(&command); assert(pending_heading);
    serial_rotator_hold_begin(); bus_parse(&command);
    assert(!pending_heading && pending_stop && !serial_rotator_hold_ready());
    check_frame(ROTOR_QUERY,0); /* An outstanding query must finish first. */
    service(0); check_frame(ROTOR_STOP,0);
    assert(!serial_rotator_hold_ready());
    service(0); check_frame(ROTOR_QUERY,0);
    if(ROTATOR==ROTOR_PROSISTEL) {
        receive((const uint8_t *)"\002A,?,025,B\r",11); service(0);
        assert(!serial_rotator_hold_end());
        service(1000); check_frame(ROTOR_QUERY,0);
        receive((const uint8_t *)"\002A,?,025,R\r",11); service(0);
        assert(serial_rotator_hold_ready() && serial_rotator_hold_end());
    } else {
        if(ROTATOR==ROTOR_SPID) receive(spid,5);
        else receive((const uint8_t *)"005;",4);
        service(0); assert(!serial_rotator_hold_end());
    }
    service(0); assert(!pending_heading && !have_target);
#endif
    puts("serial rotator service: bounded polling, full UART frames, STOP priority, malformed commands and stale readings passed");
    return 0;
}
