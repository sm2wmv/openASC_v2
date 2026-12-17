#include "wmv_bus/bus.h"
#include "wmv_bus/bus_ping.h"
#include "band_plan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "presence line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void)
{
    unsigned i;
    unsigned char data[] = {1,9,3,0x82,5};
    bus_struct_ping_status failed;
    bus_ping_init();
    data[1]=BAND_60M; bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,data);
    data[1]=BAND_6M; bus_ping_new_stamp(3,DEVICE_ID_MAINBOX,4,data);
    CHECK(bus_ping_band_conflict(1,1u<<(BAND_60M-1))==2);
    CHECK(bus_ping_band_conflict(1,1u<<(BAND_6M-1))==3);
    CHECK(!bus_ping_band_conflict(1,1u<<8));
    CHECK(!bus_ping_band_conflict(2,1u<<(BAND_60M-1)));
    bus_ping_init(); data[1]=9;
    for (i = 0; i < 256; ++i) {
        bus_ping_new_stamp((unsigned char)i, DEVICE_ID_MAINBOX, 4, data);
        CHECK(bus_ping_device_is_present((unsigned char)i) == (i >= 1 && i <= 25));
    }
    CHECK(bus_ping_get_mainbox_adresses()[0] == 1);
    bus_ping_clear_device(0); bus_ping_clear_device(255);
    CHECK(bus_ping_get_ping_data(255)->addr == 0);
    bus_ping_new_stamp(1, DEVICE_ID_MAINBOX, 5, data);
    CHECK(!memcmp(bus_ping_get_ping_data(0)->data, data, 4));
    bus_ping_new_stamp(1, DEVICE_ID_MAINBOX, 1, data);
    CHECK(bus_ping_get_ping_data(0)->data[1] == 0);
    bus_ping_clear_device(1); CHECK(bus_ping_get_mainbox_adresses()[0] == 2);
    for (i = 0; i <= BUS_PING_TIMEOUT_LIMIT; ++i) bus_ping_tick();
    CHECK(bus_ping_get_failed_count() == 24);
    CHECK(bus_ping_get_mainbox_adresses()[0] == 0);
    for (i = 2; i <= 25; ++i) {
        failed = bus_ping_get_failed_ping(); CHECK(failed.addr == i);
    }
    failed = bus_ping_get_failed_ping(); CHECK(failed.addr == 0 && failed.flags == 0 && failed.data[3] == 0);
    CHECK(!bus_ping_get_failed_count());
    bus_ping_new_stamp(1, DEVICE_ID_MAINBOX, 4, data);
    bus_ping_new_stamp(1, DEVICE_ID_ROTATOR_UNIT, 0, 0);
    CHECK(bus_ping_get_mainbox_adresses()[0] == 0);
    /* Configuration and the wire protocol permit addresses through 254.
     * The table's capacity must not impose an unrelated maximum address. */
    for(i=1;i<255;++i) {
        bus_ping_init(); bus_ping_new_stamp((uint8_t)i,DEVICE_ID_MAINBOX,4,data);
        CHECK(bus_ping_device_is_present((uint8_t)i));
        CHECK(bus_ping_get_ping_data((uint8_t)(i-1u))->addr==i);
        CHECK(bus_ping_get_device_type((uint8_t)(i-1u))==DEVICE_ID_MAINBOX);
    }
    bus_ping_init();
    {
        const uint8_t addresses[]={200,5,254,31,17,100,26},expected[]={5,17,26,31,100,200};
        for(i=0;i<sizeof addresses;++i) {
            data[1]=addresses[i]==254 ? 7 : 3;
            bus_ping_new_stamp(addresses[i],DEVICE_ID_MAINBOX,4,data);
        }
        CHECK(!memcmp(bus_ping_get_mainbox_adresses(),expected,sizeof expected));
        CHECK(bus_ping_band_conflict(1,1u<<6)==254); /* Beyond the six display slots. */
        CHECK(!bus_ping_band_conflict(254,1u<<6)); /* Exclude this station. */
        bus_ping_clear_device(5);
        CHECK(bus_ping_get_mainbox_adresses()[0]==17 && bus_ping_get_mainbox_adresses()[5]==254);
        bus_ping_new_stamp(17,DEVICE_ID_ROTATOR_UNIT,0,0);
        CHECK(bus_ping_get_mainbox_adresses()[0]==26 && bus_ping_get_mainbox_adresses()[5]==0);
        bus_ping_clear_device(254); CHECK(!bus_ping_band_conflict(1,1u<<6));
    }
    bus_ping_init();
    for(i=0;i<DEF_NR_DEVICES;++i) bus_ping_new_stamp(100+i,DEVICE_ID_DRIVER_POS,4,data);
    CHECK(!bus_ping_capacity_exceeded());
    bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,data);
    CHECK(bus_ping_capacity_exceeded() && !bus_ping_device_is_present(254));
    for(i=0;i<DEF_NR_DEVICES;++i) CHECK(bus_ping_device_is_present(100+i));
    bus_ping_clear_device(100); bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,data);
    CHECK(bus_ping_device_is_present(254) && bus_ping_capacity_exceeded());
    bus_ping_init(); CHECK(!bus_ping_capacity_exceeded());
    for(i=0;i<DEF_NR_DEVICES;++i) bus_ping_new_stamp(100+i,DEVICE_ID_DRIVER_POS,4,data);
    bus_ping_advance(BUS_PING_TIMEOUT_LIMIT+1u);
    CHECK(bus_ping_get_failed_count()==DEF_NR_DEVICES);
    failed=bus_ping_get_failed_ping(); CHECK(failed.addr==100);
    bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,data);
    CHECK(bus_ping_device_is_present(254) && !bus_ping_capacity_exceeded());
    CHECK(bus_ping_get_failed_count()==DEF_NR_DEVICES-1u); /* No unreported timeout was overwritten. */
    puts("WMV presence: all valid addresses, sorted display, complete interlocks, capacity latch, expiry and safe slot reuse passed");
    return 0;
}
