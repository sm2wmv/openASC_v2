/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include "init.h"
#include "usart.h"
#include "protocol.h"
#ifdef WMV_UPDATE_PROTOTYPE
#include "hold.h"
#endif
#ifdef OPENASC_GENERAL_IO
#include "../bootloader/general_io_app.h"
#endif
#include "../delay.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/bus_commands.h"
#include "../wmv_bus/maintenance.h"

#ifndef PROSISTEL_OFFSET
#define PROSISTEL_OFFSET 20u /* Existing installation's mechanical offset. */
#endif
static RotorParser parser;
static uint16_t current_heading, requested_heading, target_heading, poll_ms=1000, report_ms=1000;
static uint16_t sample_age=UINT16_MAX, byte_age;
static uint8_t pending_stop, pending_heading, have_heading, have_target, target_started;
static int8_t moving;
#ifdef WMV_UPDATE_PROTOTYPE
/* The heading-only controllers give no positive motor-idle indication.
 * In addition to physical isolation, require three matching heading replies
 * from distinct polls. For Prosistel require its explicit idle report. */
#define HOLD_REPORTS (ROTATOR==ROTOR_PROSISTEL ? 1u : 3u)
static uint8_t held,awaiting_reply,confirmations;
static void require_stop(void)
{
    pending_heading=have_target=awaiting_reply=confirmations=parser.count=0;
    pending_stop=1;
}

void serial_rotator_hold_begin(void)
{
    if(held) return;
    held=1;
    usart0_guard(1);
    require_stop();
}
uint8_t serial_rotator_hold_ready(void)
{
    return held && !pending_stop && !awaiting_reply && !parser.count &&
           confirmations==HOLD_REPORTS && sample_age<1000 && usart0_idle();
}
uint8_t serial_rotator_hold_end(void)
{
    if(!serial_rotator_hold_ready()) return 0;
    usart0_guard(0);
    held=0;
    return 1;
}
#endif

static uint16_t elapsed_add(uint16_t current, uint16_t elapsed)
{
    return UINT16_MAX-current<elapsed ? UINT16_MAX : current+elapsed;
}
static void bus_parse(const BUS_MESSAGE *message)
{
    if(message->cmd==BUS_CMD_PING && message->length) {
        bus_ping_new_stamp(message->from_addr,message->data[0],message->length-1,
                           (uint8_t *)(message->data+1));
        return;
    }
    if(message->to_addr!=bus_get_address()) return;
#ifdef WMV_UPDATE_PROTOTYPE
    if(held && message->cmd!=BUS_CMD_ROTATOR_STOP) return;
#endif
    if(message->cmd==BUS_CMD_ROTATOR_SET_ANGLE && message->length==3 && message->data[0]==0) {
        uint16_t target=((uint16_t)message->data[1]<<8)|message->data[2];
        uint8_t check[ROTOR_FRAME_MAX];
        if(rotor_encode(ROTATOR,ROTOR_HEADING,target,PROSISTEL_OFFSET,check)) {
            requested_heading=target; pending_heading=1;
        }
    } else if(message->cmd==BUS_CMD_ROTATOR_STOP && message->length==1 && message->data[0]==0) {
#ifdef WMV_UPDATE_PROTOTYPE
        if(held) { require_stop(); return; }
#endif
        pending_stop=1; pending_heading=0;
    }
    /* CW/CCW were never implemented for these controllers. Do not emulate
     * them with an unattended long-distance move. Absolute heading and STOP
     * use the same bus commands as before. */
}
static void service(uint16_t elapsed)
{
    uint8_t frame[ROTOR_FRAME_MAX], length, budget=32;
    int16_t byte;
    poll_ms=elapsed_add(poll_ms,elapsed);
    report_ms=elapsed_add(report_ms,elapsed);
    sample_age=elapsed_add(sample_age,elapsed);
    byte_age=elapsed_add(byte_age,elapsed);
#ifdef WMV_UPDATE_PROTOTYPE
    if(held && ((awaiting_reply && poll_ms>=1000) || (parser.count && byte_age>=250))) {
        /* A disconnected or rebooting controller may have missed STOP. */
        require_stop();
    }
#endif
    if(byte_age>=250) parser.count=0;
    while(budget-- && (byte=usart0_read())!=-1) {
        uint16_t position;
        int8_t busy;
#ifdef WMV_UPDATE_PROTOTYPE
        if(held && (byte<0 || !awaiting_reply)) {
            /* An error, unsolicited reply or extra frame invalidates the run. */
            if(awaiting_reply || confirmations) require_stop();
            continue;
        }
#endif
        if(byte<0) { parser.count=0; continue; }
        byte_age=0;
        if(rotor_receive(&parser,ROTATOR,PROSISTEL_OFFSET,(uint8_t)byte,&position,&busy)) {
            uint16_t heading=position>=360 ? position-360 : position;
            int16_t delta=(int16_t)heading-current_heading;
            if(delta>180) delta-=360;
            if(delta< -180) delta+=360;
            moving=have_heading && sample_age<3000 ? (delta>0 ? 1 : delta<0 ? -1 : 0) : 0;
            if(busy==0) moving=0;
            /* A later turn from the physical controller must not inherit a
             * completed destination. Compare SPID travel before wrapping to
             * compass degrees. An idle reply may predate a queued command. */
            if(have_target) {
                if(position==target_heading || (busy==0 && target_started)) have_target=0;
                else if(moving || busy>0) target_started=1;
            }
#ifdef WMV_UPDATE_PROTOTYPE
            if(held) {
                awaiting_reply=0;
                if(ROTATOR==ROTOR_PROSISTEL) {
                    if(busy==0) confirmations=1;
                    else require_stop();
                } else if(confirmations && (current_heading!=heading || sample_age>=2000)) {
                    require_stop();
                } else if(confirmations<HOLD_REPORTS) ++confirmations;
            }
#endif
            current_heading=heading; have_heading=1; sample_age=0;
        }
    }
#ifdef OPENASC_GENERAL_IO
    /* Age and consume controller replies before checking readiness, then
     * inspect the bus before allowing a queued heading to reach USART0. */
    BUS_MESSAGE message;
    uint8_t received=bus_check_rx_status(&message);
    uint8_t blocked=gi_app_poll(received ? &message : NULL);
    if(received && (!blocked || message.cmd==BUS_CMD_PING || message.cmd==BUS_CMD_ROTATOR_STOP))
        bus_parse(&message);
#endif
    /* Finish the current serial frame, then STOP takes priority. */
    if(pending_stop) {
        length=rotor_encode(ROTATOR,ROTOR_STOP,0,PROSISTEL_OFFSET,frame);
        if(usart0_send_frame(frame,length)) {
            pending_stop=0; have_target=0;
#ifdef WMV_UPDATE_PROTOTYPE
            /* Give the controller a quiet interval after STOP. Ignore all
             * buffered, partial and unsolicited responses until a new poll. */
            if(held) { awaiting_reply=confirmations=parser.count=0; poll_ms=0; }
#endif
        }
    } else if(pending_heading) {
        length=rotor_encode(ROTATOR,ROTOR_HEADING,requested_heading,PROSISTEL_OFFSET,frame);
        if(usart0_send_frame(frame,length)) {
            target_heading=requested_heading; pending_heading=target_started=0; have_target=1;
        }
    } else if(poll_ms>=1000) {
        length=rotor_encode(ROTATOR,ROTOR_QUERY,0,PROSISTEL_OFFSET,frame);
        if(usart0_send_frame(frame,length)) {
            poll_ms=0;
#ifdef WMV_UPDATE_PROTOTYPE
            if(held) { parser.count=0; awaiting_reply=1; }
#endif
        }
    }
#ifdef WMV_UPDATE_PROTOTYPE
    if(held) return; /* Never announce rotation allowed during maintenance. */
#endif
    if(report_ms>=1000 && have_heading && sample_age<3000 && bus_allowed_to_send() && bus_tx_available()) {
        uint16_t target=have_target ? target_heading%360 : current_heading;
        uint8_t data[7]={DEVICE_ID_ROTATOR_UNIT,0,0,0,0,0,0};
        data[2]=(uint8_t)(current_heading>>8); data[3]=(uint8_t)current_heading;
        data[4]=(uint8_t)(target>>8); data[5]=(uint8_t)target;
        data[6]=(1<<FLAG_ROTATOR_ROTATION_ALLOWED) |
            (moving>0 ? (1<<FLAG_ROTATOR_ROTATION_CW) : moving<0 ? (1<<FLAG_ROTATOR_ROTATION_CCW) : (1<<FLAG_ROTATOR_NO_ROTATION));
        if(bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,
            BUS_CMD_ROTATOR_STATUS_UPDATE,sizeof(data),data)==WMV_OK) report_ms=0;
    }
}
int main(void)
{
#ifndef OPENASC_GENERAL_IO
    BUS_MESSAGE message;
#endif
    uint8_t i;
    cli(); delay_ms(250); init_ports(); delay_ms(250);
    bus_set_address(BUS_BASE_ADDR+(~(PINE>>2)&0x0f));
    for(i=0;i<bus_get_address();++i) delay_ms(90);
    bus_init();
    bus_set_is_master(bus_get_address()==1,DEF_NR_DEVICES);
    bus_maintenance_init(); init_timer_2(); init_timer_0();
    usart0_init(ROTATOR==ROTOR_SPID ? 382 : ROTATOR==ROTOR_PROSISTEL ? 47 : 95);
    wdt_enable(WDTO_1S); sei();
    for(;;) {
        uint16_t elapsed=bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT);
#ifndef OPENASC_GENERAL_IO
        if(bus_check_rx_status(&message)) bus_parse(&message);
#endif
        service(elapsed);
        wdt_reset();
    }
}
ISR(TIMER0_COMP_vect) { bus_maintenance_tick(); }
