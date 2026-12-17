/* SPDX-License-Identifier: GPL-3.0-or-later
 * Deterministic WMV traffic study. The nodes use the production C transport.
 * One time unit is 64 CPU cycles. Timer2 = 31 units, 8N1 byte = 40 units.
 * This models wire time and foreground stalls, not AVR interrupt latency.
 */
#include <stdio.h>
#include <stdlib.h>
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include "loader_bus.h"
#include "bootloader/bus_pages.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "WMV update line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define SESSION UINT32_C(0x5137fefd)
#ifdef OPENASC_WMV_V2
enum { COMMAND=5, DATA=7, SYNC_END=10, SYNC_SIZE=11, CRC_DROP=1 };
#else
enum { COMMAND=6, DATA=8, SYNC_END=8, SYNC_SIZE=10, CRC_DROP=0 };
#endif
enum { MASTER, PANEL, DRIVER, CONTROL, RELAY, SENSOR, PEER, PEER2, NODES };
static const uint8_t addresses[NODES] = {1, 4, 12, 5, 9, 16, 20, 23};
enum { SECOND = 230400, TICK = 31, BYTE = 40, ROUND = (4*DEF_NR_DEVICES + 1)*TICK,
       DEFAULT_SPACING = 2*ROUND,
       IMAGE_SIZE = 10446, PAGES = (IMAGE_SIZE+FW_PAGE-1)/FW_PAGE };
static uint8_t image[PAGES*FW_PAGE], programmed[sizeof image];
static unsigned writes, fail_write;

uint8_t flash_page(uint32_t address, const uint8_t *bytes)
{
    CHECK(address == writes * FW_PAGE && writes < PAGES);
    CHECK(!memcmp(bytes, image + address, FW_PAGE));
    if (fail_write) return 0;
    memcpy(programmed + address, bytes, FW_PAGE);
    ++writes;
    return !memcmp(programmed + address, bytes, FW_PAGE);
}

typedef struct {
    wmv_bus nodes[NODES];
    unsigned target, spacing, now, next_tick, next_byte, sender;
    uint8_t wire[WMV_FRAME_MAX], length, position;
    unsigned next_ping[NODES], next_control, requested, commands, max_ack, blocked;
    unsigned last_sync, max_sync, busy, next_send, deadline, done;
    unsigned lost_data, corrupted, lost_reply, retries, repairs;
    unsigned page;
    uint32_t todo;
    page_receiver receiver;
    wmv_message result;
} simulation;

static void result_received(simulation *s, const wmv_message *m)
{
    uint32_t detail;
    if (!s->deadline || m->cmd != PAGE_RESULT || m->length != 15 || m->flags ||
        m->from_addr != addresses[s->target] || m->to_addr != addresses[PANEL] ||
        fw_get(m->data) != SESSION || m->data[4] != s->page || m->data[5] ||
        fw_crc(m->data, 11) != fw_get(m->data + 11)) return;
    if (s->page == 6 && !s->lost_reply) { s->lost_reply = 1; return; }
    s->deadline = 0;
    detail = fw_get(m->data + 7);
    if (m->data[6] == WRITTEN) {
        CHECK(detail == fw_crc(image + s->page*FW_PAGE, FW_PAGE));
        if (++s->page == PAGES) s->done = s->now;
        s->todo = UINT32_MAX;
        s->retries = 0;
    } else {
        CHECK(++s->retries <= 3);
        CHECK(m->data[6] == MISSING || m->data[6] == BAD_CRC);
        if (m->data[6] == MISSING) CHECK(detail == (CRC_DROP && s->page==4 ? 1u : (1u << 3)));
        s->todo = m->data[6] == MISSING ? detail : UINT32_MAX;
        ++s->repairs;
    }
}

static void send_update(simulation *s)
{
    wmv_bus *b = &s->nodes[PANEL];
    wmv_message m = {addresses[PANEL], addresses[s->target], 0, 0, FRAGMENT, 15, {0}};
    const uint8_t *page = image + s->page * FW_PAGE;
    if (s->done || s->now < s->next_send || s->now < s->deadline) return;
    if (!b->synchronized || !b->slot_active || b->occupied || b->transmitting ||
        b->tx_count || b->reply_count || b->sync_pending) return;
    fw_put(m.data, SESSION);
    m.data[4] = (uint8_t)s->page;
    m.data[5] = (uint8_t)(s->page >> 8);
    if (s->todo) {
        unsigned i = 0;
        while (!(s->todo & (UINT32_C(1) << i))) ++i;
        s->todo &= ~(UINT32_C(1) << i);
        m.data[6] = (uint8_t)i;
        memcpy(m.data + 7, page + i*PIECE, PIECE);
    } else {
        if (s->deadline) { CHECK(++s->retries <= 3); ++s->repairs; }
        m.cmd = COMMIT_PAGE;
        m.length = 14;
        fw_put(m.data + 6, fw_crc(page, FW_PAGE));
        fw_put(m.data + 10, fw_crc(m.data, 10));
        s->deadline = s->now + SECOND/2;
    }
    CHECK(wmv_send(b, &m) == WMV_OK);
    s->next_send = s->now + s->spacing;
}

static void foreground(simulation *s, unsigned id)
{
    wmv_bus *b = &s->nodes[id];
    wmv_message m;
    if (!b->synchronized) return;
    if (id == s->target && s->busy) {
        if (s->now < s->busy) return;
        s->busy = 0;
        CHECK(!b->tx_count);
        b->tx[0] = s->result;
        b->tx_count = 1;
    }
    while (wmv_receive(b, &m)) {
        if (id == PANEL) result_received(s, &m);
        if (id != s->target) continue;
        if (!s->lost_data && m.cmd == FRAGMENT && m.data[4] == 2 && m.data[6] == 3) {
            s->lost_data = 1;
            continue;
        }
        if (handle_page(&s->receiver, &m, &s->result)) {
            /* Only foreground work stalls. Timer and UART continue. */
            s->busy = s->now + (s->result.data[6] == WRITTEN ? SECOND*12/1000 : TICK);
            return;
        }
    }
    if (id == s->target) return;
    if (id == CONTROL) {
        if (s->requested && !b->tx_count) {
            unsigned delay = s->now - s->requested;
            if (delay > s->max_ack) s->max_ack = delay;
            ++s->commands;
            s->requested = 0;
        }
        if (!s->requested && s->now >= s->next_control) {
            wmv_message cmd = {addresses[CONTROL], addresses[RELAY], 0, WMV_ACK_REQUEST,
                               BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT, 1, {1}};
            if(b->hold.session) {
                CHECK(wmv_send(b, &cmd) == WMV_BLOCKED);
                ++s->blocked;
            } else {
                CHECK(wmv_send(b, &cmd) == WMV_OK);
                s->requested = s->now;
            }
            s->next_control = s->now + SECOND/4;
        }
    } else if (s->now >= s->next_ping[id]) {
        wmv_message ping = {addresses[id], 0, 0, 0, BUS_CMD_PING, 1, {DEVICE_ID_MAINBOX}};
        if (id == SENSOR) {
            ping.cmd = BUS_CMD_POWERMETER_STATUS;
            ping.length = WMV_PAYLOAD_MAX;
        }
        CHECK(wmv_send(b, &ping) == WMV_OK);
        s->next_ping[id] += id == SENSOR ? SECOND/5 : SECOND*3/2;
    }
    if (id == PANEL && s->target != NODES) send_update(s);
}

static void tick(simulation *s)
{
    unsigned i;
    s->now = s->next_tick;
    s->next_tick += TICK;
    for (i = 0; i < NODES; ++i) {
        wmv_bus *b = &s->nodes[i];
        uint8_t frame[WMV_FRAME_MAX], n;
        wmv_tick(b);
        foreground(s, i);
        n = i == s->target ? loader_next_tx(b, frame) : wmv_next_tx(b, frame);
        if (!n) continue;
        CHECK(!s->length); /* A second sender means a collision. */
        s->length = n;
        s->position = 0;
        s->sender = i;
        memcpy(s->wire, frame, n);
        s->next_byte = s->now + BYTE;
        if (frame[COMMAND] == WMV_SYNC) {
            unsigned gap = s->now - s->last_sync;
            CHECK(i == MASTER);
            if (gap > s->max_sync) s->max_sync = gap;
            s->last_sync = s->now;
        } else if (!s->corrupted && frame[COMMAND] == FRAGMENT && frame[DATA+4] == 4) {
            /* Same two damaged data bytes. V1 needs a page rewrite, V2
             * rejects this fragment on reception and requests only that piece. */
            ++s->wire[DATA+7];
            --s->wire[DATA+8];
            s->corrupted = 1;
        }
    }
}

static void receive_byte(simulation *s)
{
    unsigned i;
    s->now = s->next_byte;
    s->next_byte += BYTE;
    for (i = 0; i < NODES; ++i) {
        if (wmv_rx_byte(&s->nodes[i], s->wire[s->position]))
            s->next_tick = s->now + TICK;
    }
    if (++s->position == s->length) {
        wmv_tx_complete(&s->nodes[s->sender]);
        s->length = 0;
    }
}

static unsigned run(const char *label, unsigned target, unsigned spacing, uint8_t freeze)
{
    simulation s = {0};
    unsigned i;
    s.target = target;
    s.spacing = spacing;
    s.next_control = SECOND/8;
    s.next_tick = TICK;
    s.next_send = SECOND/5;
    s.todo = UINT32_MAX;
    writes = 0;
    memset(programmed, 0xff, sizeof programmed);
    if (target != NODES) {
        s.receiver.address = addresses[target];
        s.receiver.gateway = addresses[PANEL];
        s.receiver.session = SESSION;
        s.receiver.pages = PAGES;
    }
    for (i = 0; i < NODES; ++i) {
        CHECK(wmv_init(&s.nodes[i], addresses[i], i == MASTER, DEF_NR_DEVICES));
        if(freeze) {
            wmv_update_scope id={SESSION,addresses[PANEL],addresses[target]};
            CHECK(wmv_hold_begin(&s.nodes[i],id));
        }
        s.next_ping[i] = SECOND/12 * (1+i);
    }
    s.nodes[RELAY].defer_critical_ack = 1;
    while (s.now < 120*SECOND) {
        if (s.length && s.next_byte <= s.next_tick) receive_byte(&s);
        else tick(&s);
    }
    printf("WMV update %-15s %5.2f s, %u ACKs, max ACK %6.2f ms, max SYNC gap %.2f ms, %u retries\n",
           label, (double)s.done/SECOND, s.commands, 1000.0*s.max_ack/SECOND,
           1000.0*s.max_sync/SECOND, s.nodes[CONTROL].stats.retries);
    for (i = 0; i < NODES; ++i) {
        wmv_stats *stats = &s.nodes[i].stats;
        CHECK(!stats->sync_losses && !stats->tx_aborts && !stats->exhausted);
        CHECK(!stats->rx_full && stats->bad_checksum==CRC_DROP*s.corrupted && !stats->malformed);
    }
    if (target != NODES) {
        CHECK(s.done && s.repairs == 3 && s.lost_data && s.corrupted && s.lost_reply);
        CHECK(writes == PAGES && !memcmp(programmed, image, sizeof image));
    }
    if(freeze) {
        CHECK(s.blocked==480 && !s.commands && !s.nodes[CONTROL].stats.retries);
        CHECK(s.max_sync<SECOND*11/10);
        printf("WMV freeze: %u ordinary control requests blocked, all %u pages verified\n",
               s.blocked,writes);
    } else if (spacing || target == NODES) {
        CHECK(s.commands == 480 && !s.nodes[CONTROL].stats.retries);
        /* Bound this workload only. Exercise the two-round default and
         * slower fallback rates with both master and follower targets. */
        CHECK(s.max_ack < SECOND/10);
        if (spacing == 4*ROUND) CHECK(s.max_ack < SECOND/20);
        CHECK(s.max_sync < SECOND*11/10);
    }
    return s.max_ack;
}

static void check_guards(void)
{
    wmv_bus bus;
    page_receiver r = {0};
    wmv_message m = {4,12,0,WMV_ACK_REQUEST,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT,1,{1}};
    wmv_message reply = {0};
    uint8_t frame[WMV_FRAME_MAX];
    unsigned n, i;
    CHECK(wmv_init(&bus, 12, 0, 0));
    bus.synchronized = 1;
    bus.device_count = DEF_NR_DEVICES;
#ifdef OPENASC_WMV_V2
    {
        wmv_message open={4,12,0,2,WMV_SEQUENCE_OPEN,0,{0}};
        n=wmv_encode(&open,frame);
        for(i=0;i<n;++i) wmv_rx_byte(&bus,frame[i]);
        CHECK(bus.reply_count && !bus.rx_count);
        bus.reply_count=0;
        m.flags=3;
    }
#endif
    n = wmv_encode(&m, frame);
    for (i = 0; i < n; ++i) wmv_rx_byte(&bus, frame[i]);
    CHECK(bus.reply_count && wmv_receive(&bus, &m));
    r.session = SESSION; r.gateway = 4; r.address = 12; r.pages = PAGES;
    CHECK(!handle_page(&r, &m, &reply));
    for (i = 0; i < 48000; ++i) {
        wmv_tick(&bus);
        CHECK(!loader_next_tx(&bus, frame));
    }
    CHECK(!bus.synchronized && !bus.reply_count);
    m.cmd = FRAGMENT; m.length = 15; m.flags = 0;
    memset(m.data, 0, sizeof m.data);
    fw_put(m.data, SESSION);
    m.to_addr = 0;
    CHECK(!handle_page(&r, &m, &reply) && !r.received);
    m.to_addr = 12; m.from_addr = 3;
    CHECK(!handle_page(&r, &m, &reply) && !r.received);
    m.from_addr = 4; m.data[0] ^= 1;
    CHECK(!handle_page(&r, &m, &reply) && !r.received);
    m.data[0] ^= 1; m.data[4] = 1;
    CHECK(!handle_page(&r, &m, &reply) && !r.received);
    m.data[4] = 0; m.data[6] = PIECES;
    CHECK(!handle_page(&r, &m, &reply) && !r.received);
    for (i = 0; i < PIECES; ++i) {
        m.data[6] = (uint8_t)i;
        memcpy(m.data + 7, image + i*PIECE, PIECE);
        CHECK(!handle_page(&r, &m, &reply));
    }
    CHECK(r.received == UINT32_MAX);
    m.cmd = COMMIT_PAGE; m.length = 14;
    fw_put(m.data + 6, fw_crc(image, FW_PAGE));
    fw_put(m.data + 10, fw_crc(m.data, 10) ^ 1);
    CHECK(!handle_page(&r, &m, &reply) && !writes);
    m.data[10] ^= 1;
    fail_write = 1;
    CHECK(handle_page(&r, &m, &reply) && reply.data[6] == WRITE_FAILED);
    CHECK(!r.session && !r.next && !handle_page(&r, &m, &reply));
    fail_write = 0;
}

/* Deliberately make a master SYNC due while its foreground is blocked.
 * The loader must send it first, take its own echo and leave the pending
 * page result for a later slot. No foreground polling is involved here. */
static void check_busy_master(void)
{
    wmv_bus b;
    uint8_t frame[WMV_FRAME_MAX];
    unsigned n, i;
    CHECK(wmv_init(&b, 1, 1, DEF_NR_DEVICES));
    b.synchronized = 1;
    b.sync_pending = b.force_sync = 0;
    b.master_age = WMV_SYNC_TICKS - 1;
    b.tx[0].from_addr = 1;
    b.tx[0].to_addr = 4;
    b.tx[0].cmd = PAGE_RESULT;
    b.tx[0].length = 15;
    b.tx_count = 1;
    for (i = 0; i < 12*SECOND/1000/TICK; ++i) {
        wmv_tick(&b);
        n = loader_next_tx(&b, frame);
        if (n) break;
    }
    CHECK(n == SYNC_SIZE && frame[COMMAND] == WMV_SYNC && b.tx_count);
    for (i = 0; i < n; ++i) CHECK(wmv_rx_byte(&b, frame[i]) == (i == SYNC_END));
    wmv_tx_complete(&b);
    CHECK(b.synchronized && !b.sync_pending && b.phase == 0);
    do {
        wmv_tick(&b);
        n = loader_next_tx(&b, frame);
    } while (!n && b.phase < 10);
    CHECK(n == WMV_FRAME_MAX && frame[COMMAND] == PAGE_RESULT && !b.tx_count);
}

int main(void)
{
    unsigned i, greedy, paced;
    for (i = 0; i < IMAGE_SIZE; ++i) image[i] = (uint8_t)(i*137u + i/256u);
    memset(image + IMAGE_SIZE, 0xff, sizeof image - IMAGE_SIZE);
    check_guards();
    check_busy_master();
    run("no update", NODES, 0, 0);
    greedy = run("every slot", DRIVER, 0, 0);
    paced = run("every 2 rounds", DRIVER, DEFAULT_SPACING, 0);
    run("every 3 rounds", DRIVER, 3*ROUND, 0);
    run("every 4 rounds", DRIVER, 4*ROUND, 0);
    run("master, 2 rounds", MASTER, DEFAULT_SPACING, 0);
    run("master, 3 rounds", MASTER, 3*ROUND, 0);
    run("master, 4 rounds", MASTER, 4*ROUND, 0);
    run("driver freeze", DRIVER, DEFAULT_SPACING, 1);
    run("master freeze", MASTER, DEFAULT_SPACING, 1);
    CHECK(paced < greedy);
    return 0;
}
