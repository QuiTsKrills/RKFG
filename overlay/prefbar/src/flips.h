/* PrefBar 0.4.2 frame statistics, extracted for RKFG. Copyright (C) 2026 X1NONs. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
typedef struct { double fps, ms, low; } flips_t; /* -1 when unavailable */
#ifdef __cplusplus
extern "C" {
#endif
/* All three belong to one sampler thread. */
int flips_poll(uint64_t t_ns);     /* microseconds until the next call; -1 when unreadable */
flips_t flips_read(uint64_t t_ns); /* about once a second */
void flips_reset(void);
#ifdef __cplusplus
}
#endif
