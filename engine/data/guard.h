/* The picture guard: keeps text, the HUD and the player whole in added frames.
 * SPDX-License-Identifier: GPL-3.0-or-later. Generated data; see THIRD_PARTY_NOTICES.txt for its authors. */
#pragma once
#include <stdint.h>
/* guard.bin works for the middle between two frames, guard-third.bin and guard-thirds.bin for one and two thirds.
 * All from engine/shaders/guard.comp */
enum { GUARD_PROGRAM = 22, GUARD_RSRC2 = 0x988 };
static const uint16_t GUARD_ADDRESS_WORDS[] = {12};
static const uint32_t GUARD_RSRC1[3] = {0x602c0007, 0x602c0009, 0x602c0009};
