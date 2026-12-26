// SPDX-License-Identifier: GPL-2.0-or-later
// A small pet on the other half's OLED, with one pose per agent state.
#pragma once

#include <stdint.h>

// elapsed: milliseconds since the last change of state
void agent_pet_render(uint8_t state, uint32_t elapsed);
