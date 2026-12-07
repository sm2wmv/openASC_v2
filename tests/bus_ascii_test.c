#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wmv_bus/bus_ascii_cmd.h"
#include "wmv_bus/bus_commands.h"
static char output[1024];
static unsigned size,calls,handled;
static int capacity=100;
static int8_t command(uint8_t from,uint8_t argc,char **argv)
{
    assert(from==12 && argc==8 && !strcmp(argv[0],"x") && !strcmp(argv[7],"7"));
    ++handled; return 0;
}
const AsciiCommand bus_ascii_cmd_list[]={{"x",7,7,command}};
const uint8_t bus_ascii_cmd_cnt=1;
const char bus_ascii_cmd_help[]="help";
char bus_ascii_cmd_prompt[]="> ";
uint8_t bus_get_address(void) { return 16; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    assert(from==16 && (to==12 || to==0) && cmd==BUS_CMD_ASCII_DATA && length && length<=15);
    assert(flags==(to ? (1<<BUS_MESSAGE_FLAGS_NEED_ACK) : 0));
    ++calls;
    if(!capacity) return WMV_FULL;
    --capacity; assert(size+length<sizeof output);
    memcpy(output+size,data,length); size+=length; output[size]=0; return WMV_OK;
}
static void reset(void) { size=calls=0; output[0]=0; capacity=100; }
int main(void)
{
    char large[301];
    BUS_MESSAGE m;
    memset(large,'a',sizeof large-1); large[300]=0;
    bus_ascii_cmd_send(12,large); assert(size==300 && calls==20);
    reset(); bus_ascii_cmd_send_P(12,"123456789012345"); assert(size==15 && calls==1);
    reset(); bus_ascii_cmd_send_P(12,""); bus_ascii_cmd_send(12,NULL); assert(!calls);
    capacity=1; bus_ascii_cmd_send(0,large); assert(size==15 && calls==2);
    reset(); bus_ascii_cmd_sendf(12,"%s",large); assert(size==45 && !strcmp(output+40,"...\r\n"));
    reset(); memset(&m,0,sizeof m); m.from_addr=12; m.length=16;
    bus_ascii_cmd_parse(&m); bus_ascii_cmd_parse(NULL); assert(!calls && !handled);
    m.length=15; memcpy(m.data,"x 1 2 3 4 5 6 7",15); bus_ascii_cmd_parse(&m);
    assert(handled==1 && !strcmp(output,"> "));
    reset(); m.length=1; m.data[0]='x'; bus_ascii_cmd_parse(&m);
    assert(handled==1 && strstr(output,"Too few arguments"));
    puts("ASCII bus console: long text, full queue, exact packet boundary and parser bounds passed");
    return 0;
}
