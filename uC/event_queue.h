/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_EVENT_QUEUE_H
#define OPENASC_EVENT_QUEUE_H
#include <stdint.h>
#ifndef EVENT_LIST_SIZE
#define EVENT_LIST_SIZE 7
#endif
/* EVENT_LIST_SIZE=0 retains only the clock. */
void event_queue_init(void);
uint32_t event_queue_time(void);
void event_queue_advance(uint32_t elapsed);
#if EVENT_LIST_SIZE > 0
typedef struct {
    void (*func)(void);
    uint32_t time_target;
    unsigned char id;
} EVENT_MESSAGE;
#define SEQUENCER_EVENT_TYPE_PTT_TX_ACTIVE_ON 1
#define SEQUENCER_EVENT_TYPE_PTT_INHIBIT_ON 2
#define SEQUENCER_EVENT_TYPE_PTT_RADIO_ON 3
#define SEQUENCER_EVENT_TYPE_PTT_AMP_ON 4
#define SEQUENCER_EVENT_TYPE_PTT_TX_ACTIVE_OFF 5
#define SEQUENCER_EVENT_TYPE_PTT_RADIO_OFF 7
#define SEQUENCER_EVENT_TYPE_PTT_AMP_OFF 8
#define SEQUENCER_EVENT_TYPE_PTT_INHIBIT_OFF 9
#define EVENT_TYPE_CRITICAL_CMD_UPDATE 10
#define SEQUENCER_EVENT_TYPE_PTT_CHECK 11
int8_t event_queue_add(EVENT_MESSAGE event);
EVENT_MESSAGE event_queue_get(void);
uint8_t event_queue_pop_due(EVENT_MESSAGE *event);
void event_queue_drop(void);
unsigned char event_queue_count(void);
void event_queue_dropall(void);
unsigned char event_in_queue(void);
int event_queue_drop_id(unsigned char id);
unsigned char event_queue_check_id(unsigned char id);
uint8_t event_queue_take_overflow(void);
#endif
#endif
