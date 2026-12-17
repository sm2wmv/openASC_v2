/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "cat_stream.h"
#include "radio_interface.h"
void cat_stream_init(cat_stream *s,uint8_t model,uint8_t address)
{ memset(s,0,sizeof *s); s->model=model; s->address=address; }
/* State bits: A/B frequency, A/B TX offset, TX VFO selection. */
#define TX_VFO_VALID 16u
uint8_t cat_stream_take_response(cat_stream *s)
{
    uint8_t required=TX_VFO_VALID|(5u<<s->tx_vfo);
    if(s->model==RADIO_MODEL_KENWOOD || s->model==RADIO_MODEL_ICOM) return 1;
    if((s->refreshed&required)!=required) return 0;
    s->refreshed=0; return 1;
}
static uint8_t decimal(const uint8_t *p,uint8_t n,uint32_t *value)
{
    uint32_t v=0;
    while(n--) {
        uint8_t digit=*p++;
        if(digit<'0' || digit>'9' || v>(UINT32_MAX-(digit-'0'))/10u) return 0;
        v=v*10u+digit-'0';
    }
    *value=v; return 1;
}
static uint8_t offset(const uint8_t *p,int16_t *value)
{
    uint32_t v;
    if((p[0]!='+' && p[0]!='-') || !decimal(p+1,4,&v)) return 0;
    *value=p[0]=='-' ? -(int16_t)v : (int16_t)v;
    return 1;
}
uint8_t cat_stream_tx_hz(const cat_stream *s,uint32_t *result)
{
    uint8_t v=s->tx_vfo, required=TX_VFO_VALID|(5u<<v);
    uint32_t hz;
    int16_t shift=s->tx_offset[v];
    if(!result || s->model>RADIO_MODEL_MAX) return 0;
    if((s->valid&required)!=required) return 0;
    hz=s->vfo_hz[v];
    if(shift<0) {
        if(hz<(uint16_t)-shift) return 0;
        hz-=(uint16_t)-shift;
    } else {
        if(hz>UINT32_MAX-(uint16_t)shift) return 0;
        hz+=(uint16_t)shift;
    }
    if(hz/1000u>UINT16_MAX) return 0;
    *result=hz; return 1;
}
uint8_t cat_stream_tx_frequency(const cat_stream *s,uint16_t *result)
{
    uint32_t hz;
    if(!result || !cat_stream_tx_hz(s,&hz)) return 0;
    *result=(uint16_t)(hz/1000u); return 1;
}
static uint8_t ascii_tx(cat_stream *s,uint16_t *result)
{
    const uint8_t *p=s->prefix;
    uint8_t v, yaesu=s->model==RADIO_MODEL_FTDX101 || s->model==RADIO_MODEL_FT2000;
    uint8_t digits=s->model==RADIO_MODEL_FT2000 ? 8 : 9;
    uint32_t hz;
    int16_t shift;
    if(s->count==3 && p[0]=='F' && p[1]=='T') {
        if(p[2]>'1' || p[2]<'0') { s->valid&=~TX_VFO_VALID; s->refreshed=0; return 0; }
        s->tx_vfo=p[2]-'0'; s->valid|=TX_VFO_VALID;
        s->refreshed|=TX_VFO_VALID;
    } else if(s->count==(yaesu ? digits+2u : 13u) && p[0]=='F' && (p[1]=='A' || p[1]=='B')) {
        if(!decimal(p+2,s->count-2,&hz)) return 0;
        v=p[1]=='B'; s->vfo_hz[v]=hz; s->valid|=1u<<v;
        s->refreshed|=1u<<v;
        s->frequency_observed=v==s->tx_vfo;
    } else if(yaesu && s->count==digits+18u && ((p[0]=='I' && p[1]=='F') || (p[0]=='O' && p[1]=='I'))) {
        if(!decimal(p+5,digits,&hz) || !offset(p+5+digits,&shift) || p[digits+10]<'0' || p[digits+10]>'1' ||
           p[digits+11]<'0' || p[digits+11]>'1' || p[digits+17]<'0' || p[digits+17]>'2') return 0;
        v=p[0]=='O';
        /* FM repeater shift needs the configured shift magnitude, which IF/OI
         * do not contain. Do not label its receive frequency as TX frequency. */
        if(p[digits+17]!='0' || (s->model==RADIO_MODEL_FT2000 && p[digits+13]!='0')) {
            s->valid&=~(5u<<v); s->refreshed=0; return 0;
        }
        s->vfo_hz[v]=hz; s->tx_offset[v]=p[digits+11]=='1' ? shift : 0;
        s->valid|=5u<<v;
        s->refreshed|=5u<<v;
        s->frequency_observed=v==s->tx_vfo;
    } else if(!yaesu && s->count==37 && p[0]=='I' && p[1]=='F') {
        if(!decimal(p+2,11,&hz) || !offset(p+18,&shift) || p[23]<'0' || p[23]>'1' ||
           p[24]<'0' || p[24]>'1' || p[28]<'0' || p[28]>'1' ||
           p[30]<'0' || p[30]>'2' || p[32]<'0' || p[32]>'1') return 0;
        if(p[30]=='2') { s->valid=s->refreshed=0; return 0; } /* TS-590 memory channel needs MR. */
        s->tx_offset[0]=s->tx_offset[1]=p[24]=='1' ? shift : 0;
        s->valid|=12u|TX_VFO_VALID;
        s->refreshed|=12u|TX_VFO_VALID;
        if(s->model==RADIO_MODEL_ELECRAFT_K3) {
            s->tx_vfo=p[32]-'0'; /* K3 always receives on A. */
            if(p[28]=='0' || p[32]=='0') { s->vfo_hz[0]=hz; s->valid|=1; s->refreshed|=1; }
            s->frequency_observed=!s->tx_vfo;
        } else {
            v=p[30]-'0';
            s->tx_vfo=p[28]=='1' ? v : v^(p[32]-'0');
            /* FA/FB supply unambiguous base frequencies for the TS-590. */
        }
    } else return 0;
    return cat_stream_tx_frequency(s,result);
}
static uint8_t frequency(cat_stream *s,uint16_t *result)
{
    uint32_t khz=0;
    uint8_t i,first;
    if(s->invalid || !result) {
        if(s->invalid && s->model==RADIO_MODEL_ICOM_TX && s->prefix[3]==s->address &&
           s->prefix[4]==0x1c && s->prefix[5]==3) s->valid=s->refreshed=0;
        return 0;
    }
    if(s->model>=RADIO_MODEL_FT2000 && s->model<=RADIO_MODEL_TS590) return ascii_tx(s,result);
    if(s->model==0) {
        if(s->count<13 || s->prefix[0]!='I' || s->prefix[1]!='F') return 0;
        for(i=2;i<13;++i) {
            if(s->prefix[i]<'0' || s->prefix[i]>'9') return 0;
            if(i<10) khz=khz*10u+(s->prefix[i]-'0');
        }
    } else if(s->model==RADIO_MODEL_ICOM || s->model==RADIO_MODEL_ICOM_TX) {
        if(s->count<5 || s->prefix[0]!=0xfe || s->prefix[1]!=0xfe ||
           s->prefix[3]!=s->address) return 0;
        if(s->model==RADIO_MODEL_ICOM_TX) {
            /* A rejected private TX read must not leave an old frequency live. */
            if(s->count==5 && s->prefix[2]==RADIO_CIV_CONTROLLER && s->prefix[4]==0xfa) s->valid=s->refreshed=0;
            if(s->count<6 || s->prefix[4]!=0x1c || s->prefix[5]!=3) return 0;
            s->valid=s->refreshed=0;
            if(s->count!=11) return 0;
            first=6;
        } else {
            if(s->count!=10 || (s->prefix[4]!=0 && s->prefix[4]!=3)) return 0;
            first=5;
        }
        /* Five little-endian packed BCD bytes, 1-Hz through 1-GHz digits.
         * Validate all digits, accumulate only kHz to avoid a 32-bit Hz overflow. */
        for(i=first;i<first+5;++i) if((s->prefix[i]&15u)>9 || (s->prefix[i]>>4)>9) return 0;
        for(i=first+5;i>first+1;--i) {
            khz=khz*10u+(s->prefix[i-1]>>4);
            if(i>first+2) khz=khz*10u+(s->prefix[i-1]&15u);
        }
    } else return 0;
    if(khz>UINT16_MAX) return 0;
    s->vfo_hz[0]=khz*1000u;
    if(s->model==RADIO_MODEL_KENWOOD)
        s->vfo_hz[0]+=(uint16_t)(s->prefix[10]-'0')*100u+(s->prefix[11]-'0')*10u+s->prefix[12]-'0';
    else {
        first=s->model==RADIO_MODEL_ICOM_TX ? 6 : 5;
        s->vfo_hz[0]+=(s->prefix[first+1]&15u)*100u+(s->prefix[first]>>4)*10u+(s->prefix[first]&15u);
    }
    s->tx_offset[0]=0; s->tx_vfo=0; s->valid=TX_VFO_VALID|5u; s->refreshed=s->valid;
    s->frequency_observed=1;
    *result=(uint16_t)khz; return 1;
}
void cat_stream_binary_start(cat_stream *s,uint8_t kind)
{
    s->count=0; s->binary_kind=kind; s->binary_left=yaesu_reply_size(kind);
}
static void binary_flags(cat_stream *s,const uint8_t *p)
{
    uint8_t v=p[0]&1u;
    /* Memory check, QMB, memory tune and memory mode need other records. */
    if(p[1]&(0x02|0x08|0x10|0x40)) { s->valid=s->refreshed=0; return; }
    /* A changed selector needs fresh VFO data. An ordinary refresh retains
     * the last complete value, avoiding a momentary unknown band per poll. */
    if(!(s->valid&TX_VFO_VALID) || v!=s->tx_vfo) s->valid=s->refreshed=TX_VFO_VALID;
    s->refreshed|=TX_VFO_VALID;
    s->tx_vfo=v;
}
static void binary_vfo(cat_stream *s,const uint8_t *p,uint8_t v)
{
    uint32_t ticks=((uint32_t)p[1]<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<8)|p[4];
    int32_t shift=((uint16_t)p[5]<<8)|p[6];
    s->valid&=~(5u<<v);
    s->refreshed&=~(5u<<v);
    /* Frequency and signed clarifier are in 0.625-Hz units on MP and MKV.
     * Some Yaesu manual examples/bit diagrams are incorrect; see RADIO_CAT. */
    if(p[9]&12u) return; /* Repeater shift magnitude is not in this record. */
    if(shift&0x8000L) shift-=65536L;
    if(!(p[9]&1u)) shift=0; /* RX clarifier alone never shifts TX. */
    if(shift<0) {
        if(ticks<(uint32_t)-shift) return;
        ticks-=(uint32_t)-shift;
    } else {
        if(ticks>UINT32_MAX-(uint32_t)shift) return;
        ticks+=(uint32_t)shift;
    }
    if(ticks>104857599ul) return; /* >65535.999 kHz after TX CLAR. */
    /* Add before rounding, retaining sub-Hz units at a kHz boundary. */
    s->vfo_hz[v]=(ticks/8u)*5u+(ticks%8u)*5u/8u;
    s->tx_offset[v]=0; s->valid|=5u<<v;
    s->refreshed|=5u<<v;
    if(v==s->tx_vfo) s->frequency_observed=1;
}
static uint8_t binary_byte(cat_stream *s,uint8_t byte,uint32_t now,uint16_t *result)
{
    uint8_t kind=s->binary_kind;
    if(!s->binary_left) return 0;
    if(s->count && (uint32_t)(now-s->last_byte)>2000u) {
        s->binary_left=0; s->valid=s->refreshed=0; return 0;
    }
    s->last_byte=now;
    if(s->count<sizeof s->prefix) s->prefix[s->count]=byte;
    ++s->count;
    if(--s->binary_left) return 0;
    if(kind==YAESU_FLAGS5 || kind==YAESU_FLAGS6) binary_flags(s,s->prefix);
    else if(kind==YAESU_VFOS) {
        binary_vfo(s,s->prefix,0); binary_vfo(s,s->prefix+16,1);
    } else if(kind==YAESU_ALL) {
        binary_flags(s,s->prefix);
        binary_vfo(s,s->prefix+23,0); binary_vfo(s,s->prefix+39,1);
    } else return 0;
    return cat_stream_tx_frequency(s,result);
}
uint8_t cat_stream_byte(cat_stream *s,uint8_t byte,uint32_t now,uint16_t *result)
{
    uint8_t complete,previous;
    s->frame_length=s->frequency_observed=0;
    if(s->model==RADIO_MODEL_FT1000MP || s->model==RADIO_MODEL_FT1000MKV) return binary_byte(s,byte,now,result);
    if((uint32_t)(now-s->last_byte)>100u) { s->count=0; s->invalid=0; s->previous=0; }
    s->last_byte=now;
    previous=s->previous; s->previous=byte;
    if(s->model==RADIO_MODEL_ICOM || s->model==RADIO_MODEL_ICOM_TX) {
        if(byte==0xfc) { s->count=0; s->invalid=0; return 0; } /* CI-V collision. */
        if(byte==0xfe && s->count && previous==0xfe) {
            s->prefix[0]=s->prefix[1]=0xfe; s->count=2; s->invalid=0; return 0;
        }
        if(!s->count && byte!=0xfe) return 0;
    }
    if(byte==(s->model==0 || (s->model>=RADIO_MODEL_FT2000 && s->model<=RADIO_MODEL_TS590) ? ';' : 0xfd)) {
        if(!s->invalid && s->count<=sizeof s->prefix) s->frame_length=(uint8_t)s->count;
        complete=frequency(s,result); s->count=0; s->invalid=0; return complete;
    }
    if(s->count<sizeof s->prefix) s->prefix[s->count]=byte;
    if(s->count<64) ++s->count; else s->invalid=1;
    return 0;
}
