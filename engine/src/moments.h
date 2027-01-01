/* SPDX-License-Identifier: GPL-3.0-or-later
 * When the added pictures of each plan are shown, as parts of the way from one of the game's pictures to the next. The generators keep a
 * table for each moment, each of the pictures it may go to and each pair of the game's buffers: which picture is free changes. */
#pragma once
#include "any.h"
enum { MOMENTS = 5 };
static const float MOMENT[MOMENTS] = {1.f / 2, 2.f / 3, 1.f / 3, 1.f / 4, 3.f / 4};
static const int8_t MOMENT_OF[ANY_PLANS][3] = {{-1, -1, -1}, {0, -1, -1}, {1, -1, -1}, {2, 1, -1}, {3, 4, -1}, {3, 0, 4}};
static inline int moments(int plan) { int n = 0; while (n < 3 && MOMENT_OF[plan][n] >= 0) n++; return n; }
