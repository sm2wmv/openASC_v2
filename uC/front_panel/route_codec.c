/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "route_codec.h"
uint8_t route_valid(const uint8_t *route, uint8_t length, uint8_t capacity)
{
    uint8_t pos, begin=0;
    if (length>capacity || (length && !route)) return 0;
    for (pos=0;pos<length;++pos) {
        if (!route[pos]) return 0;
        if (route[pos]==0xff) {
            uint8_t i;
            if (pos==begin || pos+1u>=length || pos-begin>15 || route[pos+1u]==255) return 0;
            if (!route[pos+1u]) for(i=begin;i<pos;++i) if(route[i]>12) return 0;
            ++pos; begin=pos+1u;
        }
    }
    return begin==length;
}
uint8_t route_decode(const uint8_t *route,uint8_t length,uint8_t capacity,route_sink sink,void *context)
{
    uint8_t pos,begin=0;
    if (!sink || !route_valid(route,length,capacity)) return 0;
    for(pos=0;pos<length;++pos) if(route[pos]==0xff) {
        sink(route[pos+1u],pos-begin,route+begin,context);
        ++pos; begin=pos+1u;
    }
    return 1;
}
