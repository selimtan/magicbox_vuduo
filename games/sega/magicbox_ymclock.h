
/* Exact 8 MHz YM busy deadlines. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_YM_CLOCK_H
#define MAGICBOX_YM_CLOCK_H
#include <stdint.h>
#include <limits.h>
typedef struct {const void *state;double expire,base;int deadline;unsigned valid;} MBYMBusyCache;
static MBYMBusyCache mbYMCache[8];
static inline unsigned mbYMStatus(const void *state,double *expire,unsigned status,double base,int cycles) {
    if(!*expire)return status;
    MBYMBusyCache *c=&mbYMCache[((uintptr_t)state>>4)&7];
    if(!c->valid||c->state!=state||c->expire!=*expire||c->base!=base) {
        const double estimate=(*expire-base)*8000000.0;
        if(!(estimate>INT_MIN+16.0&&estimate<INT_MAX-16.0)) {
            if((*expire-(base+(double)cycles/8000000.0))>0)return status|0x80;
            *expire=0;return status;
        }
        int deadline=(int)estimate;
        unsigned corrections=0;
        while(base+(double)deadline/8000000.0<*expire&&corrections<8){++deadline;++corrections;}
        while(base+(double)(deadline-1)/8000000.0>=*expire&&corrections<8){--deadline;++corrections;}
        if(corrections==8){if((*expire-(base+(double)cycles/8000000.0))>0)return status|0x80;*expire=0;return status;}
        c->state=state;c->expire=*expire;c->base=base;c->deadline=deadline;c->valid=1;
    }
    if(cycles<c->deadline)return status|0x80;
    *expire=0;return status;
}
#endif
