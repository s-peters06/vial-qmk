// SPDX-License-Identifier: GPL-2.0-or-later
// Shows the status of coding agents, received over raw HID, on the OLED.
#pragma once

#include <stdint.h>

#define AGENT_CMD_ID 0x63 // not used by VIA (0x01-0x13) or Vial (0xFE)
#define AGENT_PROTOCOL_VERSION 1
#define AGENT_REPORT_SIZE 32
#define AGENT_ACK 0xA5 // written to the last byte of the reply

#define AGENT_DONE_TIMEOUT (5UL * 60 * 1000)   // DONE -> IDLE
#define AGENT_STALE_TIMEOUT (60UL * 60 * 1000) // no report -> IDLE

typedef enum {
    AGENT_IDLE,
    AGENT_WORKING,
    AGENT_WAITING,
    AGENT_DONE,
    AGENT_STATE_COUNT,
} agent_state_t;

// Draws the status screen. Call from oled_task_user() on the USB half.
void agent_status_render(void);
