#include "event_queue.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"events line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static void callback(void) {}
int main(void)
{
    EVENT_MESSAGE event;
    unsigned i;
    event_queue_init(); CHECK(!event_in_queue()); CHECK(!event_queue_check_id(0));
    for (i=0;i<EVENT_LIST_SIZE;++i) CHECK(event_queue_add((EVENT_MESSAGE){callback,100+i,(unsigned char)i})>=0);
    CHECK(event_queue_add((EVENT_MESSAGE){callback,1,99})==-1);
    CHECK(event_queue_get().id==0 && event_queue_count()==EVENT_LIST_SIZE);
    CHECK(event_queue_take_overflow() && !event_queue_take_overflow());
    event_queue_advance(100);
    CHECK(event_queue_pop_due(&event) && event.id==0); CHECK(!event_queue_pop_due(&event));
    CHECK(event_queue_drop_id(3)==1); CHECK(!event_queue_check_id(3));
    event_queue_dropall(); CHECK(!event_in_queue());
    event_queue_init(); event_queue_advance(UINT32_MAX-10);
    CHECK(event_queue_add((EVENT_MESSAGE){callback,event_queue_time()+20,2})==0);
    CHECK(event_queue_add((EVENT_MESSAGE){callback,event_queue_time()+5,1})==0);
    event_queue_advance(5); CHECK(event_queue_pop_due(&event) && event.id==1);
    event_queue_advance(15); CHECK(event_queue_pop_due(&event) && event.id==2);
    CHECK(!event_in_queue());
    CHECK(event_queue_add((EVENT_MESSAGE){callback,event_queue_time(),1})==0);
    CHECK(event_queue_add((EVENT_MESSAGE){callback,event_queue_time(),2})==1);
    CHECK(event_queue_pop_due(&event) && event.id==1); CHECK(event_queue_pop_due(&event) && event.id==2);
    puts("Event scheduler: full-queue retention, cancellation, equal deadlines and clock wrap passed");
    return 0;
}
