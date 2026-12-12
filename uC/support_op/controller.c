/* SJ2W RUN/inband controller. The routing words come from the original
 * support_op firmware. All delays are in ticks of the original Timer0. */
#include <avr/pgmspace.h>
#include <stdint.h>
#include <string.h>
#include "controller.h"
#include "ext_control.h"

enum {
    INBAND_KEY = 1, RUN_KEY = 2, KEYS = INBAND_KEY | RUN_KEY,
    TX_SELECTOR = 1 << 5, ROUTE_INPUTS = 0x3f,
    FIRST_WINS = 0, RUN_WINS = 1, INBAND_WINS = 2
};
enum {
    ASC_REQUEST = 1, TRANSFER = 1 << 5, RELAYS = 0x1fe0,
    INPUT_POLL = 2, INPUT_SETTLE = 10,
    PERMIT_FIRST_CHECK = 60, PERMIT_LAST_CHECK = 90, PERMIT_SETTLE = 60,
    AMP_LEAD = 30, RADIO_LEAD = 120, RADIO_TAIL = 10, AMP_TAIL = 20,
    TRANSFER_PULSE = 25
};
/* Sequenced outputs occupy bits 1..4 of each routing word. */
enum { INBAND_AMP, RUN_AMP, INBAND_RADIO, RUN_RADIO, OUTPUT_COUNT };
enum permit_state { IDLE, WAITING, CONFIRMED, FAILED };

/* Each row covers twelve valid combinations of RX selections and keys.
 * The top two selector bits choose the row. RX inputs 0x0c are exclusive. */
static const uint16_t run_table[4][12] PROGMEM = {
    {0, 10, 21, 21, 7424, 7434, 21, 21, 4224, 4234, 4245, 4245},
    {2560, 2570, 2069, 2069, 6912, 6922, 2325, 2325, 6784, 6794, 6293, 6293},
    {0, 109, 21, 21, 7936, 109, 2325, 2325, 4224, 4205, 6357, 6357},
    {2624, 109, 2133, 2133, 6976, 4461, 2325, 2325, 6848, 4205, 7829, 7829}
};
static const uint16_t inband_table[4][12] PROGMEM = {
    {0, 10, 21, 10, 7424, 7434, 21, 7434, 4224, 4234, 4245, 4234},
    {2560, 2570, 2069, 2570, 6912, 6922, 2325, 6922, 7808, 7818, 7829, 7818},
    {0, 109, 21, 109, 7936, 109, 2325, 109, 4224, 4205, 6357, 4205},
    {2624, 109, 2133, 109, 6976, 4461, 2325, 4461, 6848, 4205, 7829, 4205}
};

static uint8_t tick, poll_left, settle_left, heartbeat;
static uint8_t have_inputs, previous_inputs, routing_inputs, inband_winner;
static uint16_t route, applied_relays;
static uint8_t relays_initialized, coil_active, coil_due;
static enum permit_state permit;
static uint8_t request_tick;

struct output_state {
    uint8_t wanted, driven;
    uint8_t on_pending, on_due;
    uint8_t off_pending, off_due;
};
static struct output_state outputs[OUTPUT_COUNT];

static void drive_output(uint8_t index, uint8_t active)
{
    switch (index) {
    case INBAND_AMP:
        if (active) ext_control_inband_ptt_amp_set(); else ext_control_inband_ptt_amp_clr();
        break;
    case RUN_AMP:
        if (active) ext_control_run_ptt_amp_set(); else ext_control_run_ptt_amp_clr();
        break;
    case INBAND_RADIO:
        if (active) ext_control_inband_ptt_radio_set(); else ext_control_inband_ptt_radio_clr();
        break;
    case RUN_RADIO:
        if (active) ext_control_run_ptt_radio_set(); else ext_control_run_ptt_radio_clr();
        break;
    }
    outputs[index].driven = active;
}

static uint8_t select_inband_table(uint8_t inputs, uint8_t priority)
{
    if (priority != FIRST_WINS)
        return priority == INBAND_WINS;
    if ((inputs & KEYS) == KEYS) {
        /* A selector change while both are held must preserve the winner.
         * The original tie-break for simultaneous presses is INBAND. */
        if ((routing_inputs & KEYS) == KEYS)
            return inband_winner;
        return !(routing_inputs & RUN_KEY);
    }
    if ((inputs ^ routing_inputs) & RUN_KEY)
        return 0;
    return ((inputs ^ routing_inputs) & INBAND_KEY) != 0;
}

static void accept_inputs(uint8_t raw)
{
    uint8_t inputs = raw & ROUTE_INPUTS;
    uint8_t column;
    previous_inputs = raw;
    if (have_inputs && (inputs & KEYS))
        inputs = (inputs & ~TX_SELECTOR) | (routing_inputs & TX_SELECTOR);
    column = inputs & 0x0f;
    if (column >= 12)
        return;
    inband_winner = select_inband_table(inputs, raw >> 6);
    routing_inputs = inputs;
    have_inputs = 1;
    if (inband_winner)
        route = pgm_read_word(&inband_table[inputs >> 4][column]);
    else
        route = pgm_read_word(&run_table[inputs >> 4][column]);
}

static void poll_inputs(void)
{
    uint8_t raw;
    if (settle_left) {
        if (--settle_left)
            return;
    } else if (--poll_left) {
        return;
    } else {
        poll_left = INPUT_POLL;
        raw = ext_control_read_inputs() | (ext_control_get_priority_state() << 6);
        if (!have_inputs || raw != previous_inputs)
            settle_left = INPUT_SETTLE;
        return;
    }
    raw = ext_control_read_inputs() | (ext_control_get_priority_state() << 6);
    if (!have_inputs || raw != previous_inputs)
        accept_inputs(raw);
}

static void stop_output(uint8_t index)
{
    struct output_state *out = &outputs[index];
    out->on_pending = 0;
    out->wanted = 0;
    if (out->driven && !out->off_pending) {
        out->off_pending = 1;
        out->off_due = tick + (index >= INBAND_RADIO ? RADIO_TAIL : AMP_TAIL);
    }
}

static void update_permit(void)
{
    if (!(route & ASC_REQUEST)) {
        if (permit != IDLE)
            ext_control_run_ptt_asc_clr();
        permit = IDLE;
    } else if (permit == IDLE) {
        /* Time the acquisition window from this physical FOOTSW assertion. */
        ext_control_run_ptt_asc_set();
        request_tick = tick;
        permit = WAITING;
        stop_output(INBAND_RADIO);
        stop_output(RUN_RADIO);
    } else if (permit == WAITING) {
        uint8_t age = (uint8_t)(tick - request_tick);
        if (age < PERMIT_FIRST_CHECK)
            return;
        if (ext_control_get_openasc_ptt_in()) {
            uint8_t i;
            permit = CONFIRMED;
            /* Both radio leads start at or after FOOTSW. At acceptance their
             * pending deadlines are still ahead (120 ticks vs at most 90).
             * Keep a later deadline if a different radio has just taken over. */
            for (i = INBAND_RADIO; i <= RUN_RADIO; ++i) {
                struct output_state *out = &outputs[i];
                if (out->on_pending && (uint8_t)(out->on_due - tick) < PERMIT_SETTLE)
                    out->on_due = tick + PERMIT_SETTLE;
            }
        } else if (age == PERMIT_LAST_CHECK) {
            permit = FAILED;
        }
    } else if (permit == CONFIRMED && !ext_control_get_openasc_ptt_in()) {
        permit = FAILED;
    }
}

static void update_targets(void)
{
    uint8_t i;
    for (i = 0; i < OUTPUT_COUNT; ++i) {
        struct output_state *out = &outputs[i];
        uint8_t wanted = permit != FAILED && (route & (2u << i));
        if (!wanted) {
            if (out->wanted)
                stop_output(i);
        } else if (!out->wanted) {
            out->wanted = 1;
            out->on_pending = 1;
            out->on_due = tick + (i >= INBAND_RADIO ? RADIO_LEAD : AMP_LEAD);
        }
        /* A re-key still completes an earlier release tail before the new
         * lead expires. No stale OFF callback can cancel the new radio key. */
        if (out->off_pending && tick == out->off_due) {
            out->off_pending = 0;
            drive_output(i, 0);
        }
    }
}

static void update_relays(void)
{
    uint16_t requested = route & RELAYS;
    if (coil_active && tick == coil_due) {
        ext_control_relay_transfer_clear_all();
        coil_active = 0;
    }
    if (!have_inputs || (relays_initialized && requested == applied_relays))
        return;
    /* Finish the outgoing radio's tail before moving its route. */
    if (outputs[INBAND_RADIO].off_pending || outputs[RUN_RADIO].off_pending)
        return;
    if (!relays_initialized || ((requested ^ applied_relays) & TRANSFER)) {
        ext_control_relay_transfer_clear_all();
        if (requested & TRANSFER)
            ext_control_relay_transfer_set();
        else
            ext_control_relay_transfer_clr();
        coil_active = 1;
        coil_due = tick + TRANSFER_PULSE;
    }
    ext_control_apply_relays(requested);
    applied_relays = requested;
    relays_initialized = 1;
}

static void key_due_outputs(void)
{
    uint8_t i;
    for (i = 0; i < OUTPUT_COUNT; ++i) {
        struct output_state *out = &outputs[i];
        if (!out->on_pending || tick != out->on_due)
            continue;
        out->on_pending = 0;
        /* The permit was sampled live this tick, before applying outputs. */
        if (i < INBAND_RADIO || permit == IDLE || permit == CONFIRMED)
            drive_output(i, 1);
    }
}

void support_op_init(void)
{
    uint8_t i;
    tick = heartbeat = settle_left = 0;
    poll_left = INPUT_POLL;
    have_inputs = previous_inputs = routing_inputs = inband_winner = 0;
    route = applied_relays = 0;
    relays_initialized = coil_active = 0;
    permit = IDLE;
    memset(outputs, 0, sizeof(outputs));
    ext_control_run_ptt_asc_clr();
    ext_control_relay_transfer_clear_all();
    for (i = 0; i < OUTPUT_COUNT; ++i)
        drive_output(i, 0);
}

void support_op_tick(void)
{
    ++tick;
    poll_inputs();
    update_permit();
    update_targets();
    update_relays();
    key_due_outputs();
    if (++heartbeat == 250) {
        heartbeat = 0;
        ext_control_heartbeat_toggle();
    }
}
