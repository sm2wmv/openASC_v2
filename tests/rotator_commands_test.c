#include "front_panel/rotator_commands.h"
#include "front_panel/errors.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t connected=1,space=1,reject;
static unsigned sent,errors,attempts;
static BUS_MESSAGE messages[32];
uint8_t bus_allowed_to_send(void) { return connected; }
uint8_t bus_tx_available(void) { return space; }
uint8_t bus_get_address(void) { return 1; }
void error_handler_set(unsigned char type,unsigned char active,unsigned int data)
{ assert(active && !data && (type==ERROR_TYPE_BUS_TX_QUEUE_FULL || type==ERROR_TYPE_BUS_SYNC)); ++errors; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t command,uint8_t n,const uint8_t *data)
{
    BUS_MESSAGE *m=messages+sent;
    ++attempts;
    assert(connected && space && from==1 && to && flags==WMV_ACK_REQUEST && (n==1 || n==3));
    if(reject) return WMV_FULL;
    assert(sent<32); memset(m,0,sizeof *m);
    m->to_addr=to; m->cmd=command; m->length=n; memcpy(m->data,data,n); ++sent;
    return WMV_OK;
}
int main(void)
{
    unsigned i,before;
    assert(rotator_command(8,2,BUS_CMD_ROTATOR_SET_ANGLE,500));
    assert(sent==1 && messages[0].to_addr==8 && messages[0].data[0]==2 && messages[0].data[1]==1 && messages[0].data[2]==244);
    space=0;
    assert(!rotator_command(8,2,BUS_CMD_ROTATOR_ROTATE_CW,0) && errors==1);
    assert(rotator_command(8,2,BUS_CMD_ROTATOR_STOP,0) && rotator_stops_pending());
    for(i=0;i<100;++i) assert(rotator_command(8,2,BUS_CMD_ROTATOR_STOP,0));
    assert(sent==1 && attempts==1); /* Repeated requests share the same pending stop. */
    space=1; reject=1; rotator_commands_poll(); assert(rotator_stops_pending() && sent==1);
    reject=0;
    assert(!rotator_command(9,3,BUS_CMD_ROTATOR_ROTATE_CCW,0));
    rotator_commands_poll(); assert(!rotator_stops_pending() && sent==2);
    assert(messages[1].to_addr==8 && messages[1].cmd==BUS_CMD_ROTATOR_STOP && messages[1].data[0]==2);
    rotator_commands_poll(); assert(sent==2); /* No failed start replays after stop. */
    assert(rotator_command(9,3,BUS_CMD_ROTATOR_ROTATE_CCW,0));
    connected=0;
    assert(rotator_command(9,3,BUS_CMD_ROTATOR_STOP,0));
    assert(!rotator_command(9,3,BUS_CMD_ROTATOR_SET_ANGLE,65535));
    rotator_commands_poll(); assert(rotator_stops_pending() && sent==3);
    connected=1; rotator_commands_poll(); assert(!rotator_stops_pending() && sent==4);
    space=0;
    for(i=0;i<6;++i) assert(rotator_command(20+i,i,BUS_CMD_ROTATOR_STOP,0));
    assert(!rotator_command(30,0,BUS_CMD_ROTATOR_STOP,0)); /* Full staging cannot overwrite an accepted stop. */
    space=1;
    for(i=0;i<6;++i) {
        before=sent; rotator_commands_poll(); assert(sent==before+1);
        assert(messages[before].cmd==BUS_CMD_ROTATOR_STOP && messages[before].to_addr==20+i && messages[before].data[0]==i);
    }
    assert(!rotator_stops_pending());
    assert(!rotator_command(0,0,BUS_CMD_ROTATOR_STOP,0));
    assert(!rotator_command(8,2,0xff,0));
    assert(rotator_command(8,2,BUS_CMD_ROTATOR_SET_ANGLE,65535));
    assert(messages[sent-1].data[1]==255 && messages[sent-1].data[2]==255);
    puts("Rotators: stop retention, deduplication, FIFO limits, backpressure/offline recovery, no delayed starts and wire format passed");
    return 0;
}
