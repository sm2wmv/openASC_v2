#include "wmv_bus/bus.h"
#include "wmv_bus/bus_ping.h"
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
    puts("WMV presence: address limits, expiry, failure reporting and reuse passed");
    return 0;
}
