#include "front_panel/powermeter.h"
#include <assert.h>
#include <stdio.h>
static unsigned repaints;
void display_handler_new_view_powermeter(void) { ++repaints; }
int main(void)
{
    const unsigned ranges[]={150,1000,1500,2000,3000,5000,10000,15000};
    unsigned type;
    powermeter_init(100,50); assert(!powermeter_is_active());
    assert(powermeter_get_text_update_rate()==100 && powermeter_get_bargraph_update_rate()==50);
    powermeter_set_active(1); powermeter_set_active(1); assert(repaints==1);
    for(type=0;type<8;++type) {
        powermeter_update_values(65535,65535,65535,(unsigned char)type);
        assert(powermeter_get_fwd_power()==65535 && powermeter_get_ref_power()==65535 && powermeter_get_vswr()==65535);
        assert(powermeter_bar_percent(ranges[type],0)==100);
        assert(powermeter_bar_percent(ranges[type]/2,0)==50);
        assert(powermeter_bar_percent(65535,0)==100 && powermeter_bar_percent(65535,1)==100);
        assert(powermeter_bar_percent(ranges[type]/3,1)>=99);
    }
    powermeter_update_values(0,0,0,255); assert(!powermeter_bar_percent(1000,0));
    powermeter_set_active(0); assert(!powermeter_is_active() && repaints==2);
    puts("Power meter: all pickup ranges, live type changes, integer scaling and saturation passed");
    return 0;
}
