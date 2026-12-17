#include "front_panel/sub_menu.h"
#include "front_panel/output_routes.h"
#include "front_panel/antenna_ctrl.h"
#include "front_panel/eeprom.h"
#include "front_panel/ethernet.h"
#include "internal_comm.h"
#include "wmv_bus/bus.h"
#include "remote_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
static unsigned char types[4], tx, receiver, command, len, data[15], removed;
static enum enum_inhibit_state inhibit;
static unsigned char transmitting;
static unsigned notifications;
static uint32_t now;
uint32_t event_queue_time(void) { return now; }
uint8_t main_get_ptt_interlock_input(void) { return 1; }
unsigned char bus_check_critical_cmd_state(void) { return 0; }
unsigned char internal_comm_check_critical_cmd_state(void) { return 0; }
unsigned char antenna_ctrl_get_sub_menu_type(unsigned char i) { assert(i<4); return types[i]; }
void eeprom_get_ant_sub_menu_array_structure(unsigned char band,unsigned char i,struct_sub_menu_array *p)
{ assert(band>=1 && band<=9 && i<4); memset(p,0,sizeof *p); p->direction_count=8; }
void eeprom_get_ant_sub_menu_stack_structure(unsigned char band,unsigned char i,struct_sub_menu_stack *p)
{ assert(band>=1 && band<=9 && i<4); memset(p,0,sizeof *p); p->comb_count=6; }
enum enum_inhibit_state main_get_inhibit_state(void) { return inhibit; }
unsigned char ethernet_is_active(void) { return 1; }
void ethernet_send_data(unsigned char s,unsigned char c,unsigned char l,unsigned char *p)
{ assert(s==ETHERNET_BROADCAST_SOCKET && c==REMOTE_COMMAND_ROTATOR_SET_HEADING && l==4 && p[0]<4 && !p[1] && p[2]<8 && !p[3]); ++notifications; }
void display_handler_repaint(void) { }
void main_update_critical_list(void) {}
void error_handler_set(unsigned char e,unsigned char on,unsigned int value) { (void)e;(void)on;(void)value; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char sequencer_inputs_held(void) { return 0; }
unsigned char bus_allowed_to_send(void) { return 1; }
unsigned char bus_tx_available(void) { return 1; }
unsigned char internal_comm_is_tx_queue_full(void) { return 0; }
static void drain(void) { unsigned i=0; while(output_routes_busy() && ++i<100) { now+=10; output_routes_poll(); } assert(i<100); }
unsigned char bus_get_address(void) { return 1; }
bus_result bus_add_tx_message(unsigned char from,unsigned char to,unsigned char flags,unsigned char cmd,unsigned char length,const unsigned char *p)
{ assert(from==1 && flags==1); if(!length) { ++removed; return (bus_result)0; } ++tx; receiver=to; command=cmd; len=length; memcpy(data,p,length); return (bus_result)0; }
unsigned char internal_comm_add_tx_message(unsigned char cmd,unsigned char length,char *p)
{ ++tx; receiver=0; command=cmd; len=length; memcpy(data,p,length); return 1; }
int main(void)
{
    unsigned i,n;
    struct_sub_menu_array *a;
    struct_sub_menu_stack *s;
    status.selected_band=1;
    types[0]=SUBMENU_VERT_ARRAY; types[1]=SUBMENU_STACK;
    sub_menu_load(1);
    assert(sub_menu_get_count()==2 && sub_menu_get_combination_count(0)==8);
    assert(sub_menu_get_combination_count(1)==6 && sub_menu_get_combination_count(255)==0);
    a=sub_menu_get_array_ptr(0); s=sub_menu_get_stack_ptr(1);
    assert((void*)a==(void*)sub_menu_get_stack_ptr(0)); /* Mutually exclusive storage. */
    for(i=0;i<256;++i) {
        sub_menu_set_current_pos(0,(unsigned char)i);
        assert(sub_menu_get_current_pos(0)<8);
        if(i>=8) assert(!sub_menu_get_text(0,(unsigned char)i)[0]);
    }
    sub_menu_set_current_pos(0,0); sub_menu_pos_down(0); assert(sub_menu_get_current_pos(0)==7);
    sub_menu_pos_up(0); assert(sub_menu_get_current_pos(0)==0);
    a->direction_count=255; assert(sub_menu_get_combination_count(0)==0); sub_menu_pos_up(0);
    a->direction_count=8;
    a->output_str_dir_length[0]=4; memcpy(a->output_str_dir[0],(unsigned char[]){1,2,255,4},4);
    sub_menu_send_data_to_bus(0,0); drain(); assert(tx==1 && receiver==4 && command==0x26 && len==2);
    a->output_str_dir_length[0]=10; memset(a->output_str_dir[0],1,10); a->output_str_dir[0][9]=255;
    sub_menu_send_data_to_bus(0,0); assert(tx==1 && !removed);
    a->output_str_dir_length[0]=0; sub_menu_send_data_to_bus(0,0); drain(); assert(removed==1);
    s->output_str_comb_length[0]=3; memcpy(s->output_str_comb[0],(unsigned char[]){3,255,0},3);
    sub_menu_send_data_to_bus(1,0); drain(); assert(tx==2 && receiver==0 && command==0x29);
    inhibit=INHIBIT_NOT_OK_TO_SEND; transmitting=1; n=tx;
    sub_menu_send_data_to_bus(1,0); sub_menu_set_array_dir(0); assert(tx==n);
    transmitting=0;
    a->output_str_dir_length[1]=3; memcpy(a->output_str_dir[1],(unsigned char[]){4,255,4},3);
    s->output_str_comb_length[2]=3; memcpy(s->output_str_comb[2],(unsigned char[]){5,255,5},3);
    /* Switching focus during the knob delay must not lose the first selection. */
    status.sub_menu_antenna_index=0; sub_menu_set_current_pos(0,1);
    status.sub_menu_antenna_index=1; sub_menu_set_current_pos(1,2);
    sub_menu_activate_all(); drain();
    assert(output_route_uses(ROUTE_SUBMENU1,4));
    assert(output_route_uses(ROUTE_SUBMENU2,5) && !output_route_uses(ROUTE_SUBMENU2,0));
    assert(sub_menu_get_current_pos(0)==1 && sub_menu_get_current_pos(1)==2);
    n=tx; sub_menu_activate_all(); drain(); assert(tx==n); /* No redundant relay changes. */
    {
        unsigned before=notifications,clears=removed;
        status.selected_band=0;
        assert(!sub_menu_get_count() && !sub_menu_get_combination_count(0));
        sub_menu_pos_up(0); sub_menu_pos_down(1); sub_menu_set_current_pos(0,0);
        sub_menu_set_array_dir(0); sub_menu_set_stack_comb(0);
        sub_menu_send_data_to_bus(0,0); sub_menu_activate_all(); drain();
        assert(tx==n && removed==clears && notifications==before);
        assert(sub_menu_get_current_pos(0)==1 && sub_menu_get_current_pos(1)==2);
        status.selected_band=BAND_MAX+1; assert(!sub_menu_get_count());
        status.selected_band=1;
    }
    sub_menu_load(0); assert(sub_menu_get_count()==0);
    types[2]=SUBMENU_VERT_ARRAY; sub_menu_load(1);
    sub_menu_get_array_ptr(0)->direction_count=0;
    sub_menu_set_array_dir(3);
    assert(status.sub_menu_antenna_index==2 && sub_menu_get_current_pos(2)==3);
    types[0]=SUBMENU_STACK; types[2]=SUBMENU_STACK; sub_menu_load(1);
    sub_menu_get_stack_ptr(0)->comb_count=0;
    sub_menu_set_stack_comb(2);
    assert(status.sub_menu_antenna_index==1 && sub_menu_get_current_pos(1)==2);
    /* Skip empty menus, but do not redirect an unsupported choice to a different live antenna. */
    sub_menu_get_stack_ptr(1)->comb_count=3; sub_menu_set_stack_comb(5);
    assert(status.sub_menu_antenna_index==1 && sub_menu_get_current_pos(1)==2 && !sub_menu_get_current_pos(2));
    types[0]=SUBMENU_VERT_ARRAY; sub_menu_load(1);
    a=sub_menu_get_array_ptr(0);
    for(i=1;i<=8;++i) {
        unsigned j,before;
        a->direction_count=(uint8_t)i; sub_menu_set_current_pos(0,0); before=notifications;
        for(j=0;j<i;++j) { sub_menu_pos_down(0); assert(sub_menu_get_current_pos(0)==i-1u-j); }
        for(j=0;j<i;++j) { sub_menu_pos_up(0); assert(sub_menu_get_current_pos(0)==(j+1u)%i); }
        assert(notifications-before==(i==1 ? 0 : 2*i));
    }
    puts("Submenus: shared storage, zero/invalid counts, wrap, malformed routes, local/remote commands and TX inhibit passed");
    return 0;
}
