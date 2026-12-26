// SPDX-License-Identifier: GPL-2.0-or-later
#include QMK_KEYBOARD_H
#include <stdio.h>
#include "via.h"
#include "agent_status.h"
#include "agent_pet.h"
#include "transactions.h"

extern const unsigned char font[]; // OLED_FONT_H, already included by the OLED driver

#define BLINK_MS 500
#define SYNC_MS 500      // repeat, so that the other half recovers after a reconnect
#define SYNC_RETRY_MS 50 // after a change or a failed transfer

#define LINE_CHARS (OLED_DISPLAY_WIDTH / OLED_FONT_WIDTH)
#define SPINNER_X 104

static struct {
    uint8_t  state;
    uint8_t  working;
    uint8_t  waiting;
    bool     wake;        // switch the display on at the next redraw
    uint32_t state_since; // last change of state
    uint32_t last_report;
} agent;

// Called by via.c for commands that VIA and Vial do not know. via.c sends the
// buffer back afterwards, so raw_hid_send() must not be called here.
void raw_hid_receive_kb(uint8_t *data, uint8_t length) {
    if (length < AGENT_REPORT_SIZE || data[0] != AGENT_CMD_ID || data[1] != AGENT_PROTOCOL_VERSION || data[2] >= AGENT_STATE_COUNT) {
        data[0] = id_unhandled;
        return;
    }

    agent.last_report = timer_read32();
    if (data[2] != agent.state) {
        agent.state       = data[2];
        agent.state_since = agent.last_report;
        agent.wake        = true;
    }
    agent.working = data[3];
    agent.waiting = data[4];

    data[AGENT_REPORT_SIZE - 1] = AGENT_ACK;
}

static void expire_state(void) {
    if (agent.state == AGENT_IDLE) {
        return;
    }
    bool done_expired = agent.state == AGENT_DONE && timer_elapsed32(agent.state_since) >= AGENT_DONE_TIMEOUT;
    if (done_expired || timer_elapsed32(agent.last_report) >= AGENT_STALE_TIMEOUT) {
        agent.state       = AGENT_IDLE;
        agent.state_since = timer_read32();
        agent.working     = 0;
        agent.waiting     = 0;
    }
}

// Stretches 8 vertical pixels to 16.
static uint16_t double_bits(uint8_t bits) {
    uint16_t result = 0;
    for (uint8_t i = 0; i < 8; i++) {
        if (bits & (1 << i)) {
            result |= 3 << (2 * i);
        }
    }
    return result;
}

// Three dots, one of them large; the large one moves with each frame.
static uint16_t spinner_column(uint8_t x, uint8_t frame) {
    uint8_t dot = x / 8;
    uint8_t col = x % 8;
    if (dot > 2) {
        return 0;
    }
    if (dot == frame % 3) {
        return col < 6 ? 0x07E0 : 0;
    }
    return (col == 2 || col == 3) ? 0x0180 : 0;
}

// Lines 1-2: state in double size. The driver only sends changed blocks.
static void render_state(void) {
    static const char *const names[AGENT_STATE_COUNT] = {"IDLE", "WORKING", "WAITING", "DONE"};

    const char *name    = names[agent.state];
    uint8_t     width   = strlen(name) * OLED_FONT_WIDTH * 2;
    uint32_t    elapsed = timer_elapsed32(agent.state_since);
    // Only shift in states that keep the display on: each shift is a redraw, and
    // redraws would stop IDLE and DONE from ever switching it off.
    bool    stays_on = agent.state == AGENT_WORKING || agent.state == AGENT_WAITING;
    uint8_t shift    = stays_on ? (elapsed / AGENT_SHIFT_MS) % AGENT_SHIFT_STEPS : 0;

    for (uint8_t x = 0; x < OLED_DISPLAY_WIDTH; x++) {
        uint16_t column = 0;
        if (x >= shift && x - shift < width) {
            uint8_t source = (x - shift) / 2;
            uint8_t letter = name[source / OLED_FONT_WIDTH];
            column         = double_bits(pgm_read_byte(&font[(letter - OLED_FONT_START) * OLED_FONT_WIDTH + source % OLED_FONT_WIDTH]));
        } else if (agent.state == AGENT_WORKING && x >= SPINNER_X) {
            column = spinner_column(x - SPINNER_X, (elapsed / AGENT_FRAME_MS) % 3);
        }
        oled_write_raw_byte(column & 0xFF, x);
        oled_write_raw_byte(column >> 8, x + OLED_DISPLAY_WIDTH);
    }
}

// Writes a full line, padded with spaces so that old text disappears.
static void render_line(uint8_t line, const char *text) {
    char buffer[LINE_CHARS + 1];
    snprintf(buffer, sizeof(buffer), "%-*s", LINE_CHARS, text);
    oled_set_cursor(0, line);
    oled_write(buffer, false);
}

static void render_counts(void) {
    char text[LINE_CHARS + 1] = "";
    if (agent.working && agent.waiting) {
        // The long form only fits with single digits.
        bool fits = agent.working < 10 && agent.waiting < 10;
        snprintf(text, sizeof(text), fits ? "%u working / %u waiting" : "%u work / %u wait", agent.working, agent.waiting);
    } else if (agent.working) {
        snprintf(text, sizeof(text), "%u working", agent.working);
    } else if (agent.waiting) {
        snprintf(text, sizeof(text), "%u waiting", agent.waiting);
    }
    render_line(2, text);
}

static void render_layer(void) {
    static const char *const names[] = {"Default", "Lower", "Raise", "Adjust"};

    char    text[LINE_CHARS + 1];
    uint8_t layer = get_highest_layer(layer_state);
    snprintf(text, sizeof(text), "Layer: %s", layer < ARRAY_SIZE(names) ? names[layer] : "?");
    render_line(3, text);
}

void agent_status_render(void) {
    expire_state();

    bool waiting = agent.state == AGENT_WAITING;
    // Inverting does not reset the OLED timeout, so keep the display on here.
    if (agent.wake || waiting) {
        agent.wake = false;
        oled_on();
    }
    oled_invert(waiting && (timer_elapsed32(agent.state_since) / BLINK_MS) % 2 == 0);

    // Any redraw switches the display on, so leave it alone while it is off.
    // A key press or a new state wakes it.
    if (!is_oled_on()) {
        return;
    }
    render_state();
    render_counts();
    render_layer();
}

// --- Other half ---------------------------------------------------------------

static volatile uint8_t synced_state = AGENT_IDLE;

// Runs during a transfer between the halves, so it only copies the state.
static void receive_state(uint8_t in_length, const void *in_data, uint8_t out_length, void *out_data) {
    if (in_length == sizeof(uint8_t)) {
        synced_state = *(const uint8_t *)in_data;
    }
}

void keyboard_post_init_user(void) {
    transaction_register_rpc(USER_SYNC_AGENT, receive_state);
}

void housekeeping_task_user(void) {
    static uint32_t last_attempt = 0;
    static uint8_t  sent_state   = AGENT_STATE_COUNT; // nothing sent yet

    if (!is_keyboard_master()) {
        return;
    }
    uint8_t state = agent.state;
    if (timer_elapsed32(last_attempt) < (state == sent_state ? SYNC_MS : SYNC_RETRY_MS)) {
        return;
    }
    last_attempt = timer_read32();
    bool ok      = transaction_rpc_send(USER_SYNC_AGENT, sizeof(state), &state);
    sent_state   = ok ? state : AGENT_STATE_COUNT;
}

void agent_status_render_other_half(void) {
    static uint8_t  state = AGENT_IDLE;
    static uint32_t since = 0;

    if (state != synced_state) {
        state = synced_state;
        since = timer_read32();
    }
    // SPLIT_OLED_ENABLE switches this display on and off with the other one.
    // Drawing while it is off would switch it on again.
    if (is_oled_on()) {
        agent_pet_render(state, timer_elapsed32(since));
    }
}
