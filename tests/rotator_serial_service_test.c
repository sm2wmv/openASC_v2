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
    UCSR0A=(1<<TXC0); /* Simulate the last physical stop bit. */
}
static void receive(const uint8_t *bytes,unsigned n)
{
    while(n--) { UDR0=*bytes++; USART0_RX_vect(); }
}
#ifdef WMV_UPDATE_PROTOTYPE
static void response(uint8_t heading,uint8_t busy)
{
    uint8_t spid[]={87,3,6,heading,32};
    uint8_t prosistel[]="\002A,?,025,R\r";
    uint8_t green[]="005;";
    assert(heading==5 || heading==6);
    prosistel[7]=green[2]=(uint8_t)('0'+heading);
    prosistel[9]=busy ? 'B' : 'R';
    if(ROTATOR==ROTOR_SPID) receive(spid,5);
    else if(ROTATOR==ROTOR_PROSISTEL) receive(prosistel,11);
    else receive(green,4);
    service(0);
}
static void poll(void)
{
    service(1000);
    check_frame(ROTOR_QUERY,0);
    assert(!serial_rotator_hold_ready());
}
static void qualify(uint8_t heading)
{
    for(unsigned i=0;i<HOLD_REPORTS;++i) {
        poll(); response(heading,0);
        assert(serial_rotator_hold_ready()==(i+1==HOLD_REPORTS));
    }
}
#endif
static void sample_position(uint8_t degrees,uint8_t busy)
{
    uint8_t spid[]={87,3,6,degrees,32};
    uint8_t prosistel[]="\002A,?,020,R\r";
    uint8_t heron[]="000;";
    assert(degrees<10);
    prosistel[7]+=degrees; prosistel[9]=busy ? 'B' : 'R'; heron[2]+=degrees;
    if(ROTATOR==ROTOR_SPID) receive(spid,5);
    else if(ROTATOR==ROTOR_PROSISTEL) receive(prosistel,11);
    else receive(heron,4);
    service(1000);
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
    assert(!have_target); /* Arrival retires the destination. */
    {
        const uint16_t goal=ROTATOR==ROTOR_SPID ? 366 : 15;
        command.data[1]=goal>>8; command.data[2]=(uint8_t)goal;
        bus_parse(&command); service(0); check_frame(ROTOR_HEADING,goal);
        sample_position(6,1);
        assert(have_target && reports==2 && (last_report[6]&(1<<FLAG_ROTATOR_ROTATION_CW)));
        /* 6 degrees is not 366. A pending retarget behind the query cannot
         * appear on the map until the new command reaches the UART. */
        command.data[1]=0; command.data[2]=8; bus_parse(&command);
        sample_position(7,1);
        assert(pending_heading && reports==3 && !last_report[4] && last_report[5]==goal%360);
        check_frame(ROTOR_QUERY,0); service(0); check_frame(ROTOR_HEADING,8);
        sample_position(8,0); check_frame(ROTOR_QUERY,0);
        assert(reports==4 && !have_target);
        sample_position(9,1); check_frame(ROTOR_QUERY,0);
        assert(reports==5 && last_report[3]==9 && last_report[5]==9);
    }
    for(i=0;i<40;++i) { UDR0='x'; UCSR0A=0; USART0_RX_vect(); }
    service(0); assert(current_heading==9 && parser.count==0); /* RX overflow clears partial input. */
    service(3000); assert(reports==5); /* Stale readings are no longer broadcast as current. */
#ifdef WMV_UPDATE_PROTOTYPE
    bus_parse(&command); assert(pending_heading);
    serial_rotator_hold_begin(); bus_parse(&command);
    assert(!pending_heading && pending_stop && !serial_rotator_hold_ready());
    check_frame(ROTOR_QUERY,0);
    UCSR0A=0; /* Simulate a last byte still on the wire despite empty UDR. */
    service(0); assert(pending_stop && !(UCSR0B&(1<<UDRIE0)));
    UCSR0A=(1<<TXC0); service(0); check_frame(ROTOR_STOP,0);
    response(5,0); /* Unsolicited before the first post-STOP query. */
    assert(!serial_rotator_hold_ready());
    service(999); assert(!(UCSR0B&(1<<UDRIE0)));
    service(1); check_frame(ROTOR_QUERY,0);
    UCSR0A=0; response(5,0); /* Bytes received before the query finished. */
    assert(!serial_rotator_hold_ready() && !confirmations);
    UCSR0A=(1<<TXC0);
    service(1000); check_frame(ROTOR_STOP,0); /* Missing response. */
    if(ROTATOR==ROTOR_PROSISTEL) {
        poll(); response(5,1);
        check_frame(ROTOR_STOP,0);
        assert(!serial_rotator_hold_end());
    } else {
        poll(); response(5,0); assert(!serial_rotator_hold_end());
        poll(); response(5,0); assert(!serial_rotator_hold_end());
        poll(); response(6,0); /* A changed position restarts the count. */
        assert(!confirmations && !serial_rotator_hold_end());
        check_frame(ROTOR_STOP,0);
        poll(); response(6,0);
        response(6,0); /* More than one reply to one poll never qualifies. */
        assert(!confirmations && !serial_rotator_hold_end());
        check_frame(ROTOR_STOP,0);
    }
    qualify(5);
    for(i=0;i<18;i++) { /* Silence beyond the gateway timeout never releases a hold. */
        poll(); service(1000); check_frame(ROTOR_STOP,0);
        assert(!confirmations && !serial_rotator_hold_end());
    }
    poll();
    UCSR0A=(1<<FE0)|(1<<TXC0); UDR0=0; USART0_RX_vect();
    UCSR0A=(1<<TXC0); response(5,0);
    check_frame(ROTOR_STOP,0);
    assert(!serial_rotator_hold_ready());
    qualify(5);
    serial_rotator_hold_begin(); /* Retrying a hold must not restart STOP. */
    assert(serial_rotator_hold_ready());
    command.cmd=BUS_CMD_ROTATOR_STOP; command.length=1;
    bus_parse(&command); service(0); check_frame(ROTOR_STOP,0);
    assert(!serial_rotator_hold_ready());
    qualify(6);
    assert(serial_rotator_hold_end());
    service(0); assert(!pending_heading && !have_target);
    /* A restored EEPROM hold on a fresh startup requires fresh evidence. */
    serial_rotator_hold_begin(); service(0); check_frame(ROTOR_STOP,0);
    assert(!serial_rotator_hold_ready());
    qualify(6); assert(serial_rotator_hold_end());
#endif
    puts("serial rotator service: bounded polling, full UART frames, STOP priority, malformed commands and stale readings passed");
    return 0;
}
