/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "event_queue.h"
#include "atomic.h"
#include <string.h>
static uint32_t now;
#if EVENT_LIST_SIZE > 0
static EVENT_MESSAGE events[EVENT_LIST_SIZE];
static uint8_t count, overflow;
#endif
void event_queue_init(void)
{
    OPENASC_ATOMIC {
        now=0;
#if EVENT_LIST_SIZE > 0
        memset(events,0,sizeof events);
        count=overflow=0;
#endif
    }
}
uint32_t event_queue_time(void)
{
    uint32_t result;
    OPENASC_ATOMIC { result=now; }
    return result;
}
void event_queue_advance(uint32_t elapsed) { OPENASC_ATOMIC { now+=elapsed; } }
#if EVENT_LIST_SIZE > 0
int8_t event_queue_add(EVENT_MESSAGE event)
{
    int8_t result = -1;
    OPENASC_ATOMIC {
        uint8_t index, i;
        if (!event.func || count == EVENT_LIST_SIZE) overflow = 1;
        else {
            for (index=0; index<count; ++index)
                if ((int32_t)(event.time_target-events[index].time_target)<0) break;
            for (i=count; i>index; --i) events[i]=events[i-1];
            events[index]=event; ++count; result=(int8_t)index;
        }
    }
    return result;
}
EVENT_MESSAGE event_queue_get(void)
{
    EVENT_MESSAGE event;
    OPENASC_ATOMIC {
        memset(&event,0,sizeof event);
        if (count) event=events[0];
    }
    return event;
}
void event_queue_drop(void)
{
    OPENASC_ATOMIC {
        if (count) { --count; memmove(events,events+1,count*sizeof events[0]); }
    }
}
uint8_t event_queue_pop_due(EVENT_MESSAGE *event)
{
    uint8_t found=0;
    if (!event) return 0;
    OPENASC_ATOMIC {
        if (count && (int32_t)(now-events[0].time_target)>=0) {
            *event=events[0]; --count; memmove(events,events+1,count*sizeof events[0]); found=1;
        }
    }
    return found;
}
unsigned char event_queue_count(void) { return count; }
unsigned char event_in_queue(void) { return count != 0; }
void event_queue_dropall(void) { OPENASC_ATOMIC { count=0; } }
int event_queue_drop_id(unsigned char id)
{
    uint8_t i, retained=0, dropped;
    OPENASC_ATOMIC {
        for (i=0;i<count;++i) if (events[i].id!=id) events[retained++]=events[i];
        dropped=count-retained; count=retained;
    }
    return dropped;
}
unsigned char event_queue_check_id(unsigned char id)
{
    uint8_t i, found=0;
    OPENASC_ATOMIC { for (i=0;i<count;++i) if (events[i].id==id) { found=1; break; } }
    return found;
}
uint8_t event_queue_take_overflow(void)
{
    uint8_t result;
    OPENASC_ATOMIC { result=overflow; overflow=0; }
    return result;
}
#endif
