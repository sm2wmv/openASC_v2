/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_PARSE_NUMBER_H
#define OPENASC_PARSE_NUMBER_H
#include <stdint.h>
static inline uint8_t parse_number(const char *text,int32_t min,int32_t max,int32_t *value)
{
    uint32_t magnitude=0;
    int32_t result;
    uint8_t negative=0;
    if(!text || !value) return 0;
    if(*text=='-' || *text=='+') { negative=*text=='-'; ++text; }
    if(!*text) return 0;
    while(*text) {
        uint8_t digit=(uint8_t)(*text++-'0');
        if(digit>9 || magnitude>(2147483647UL-digit)/10u) return 0;
        magnitude=magnitude*10u+digit;
    }
    result=negative ? -(int32_t)magnitude : (int32_t)magnitude;
    if(result<min || result>max) return 0;
    *value=result; return 1;
}
#endif
