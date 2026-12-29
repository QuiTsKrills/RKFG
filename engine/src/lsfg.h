/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
/* The file tools/lsfg/make.py writes: header, block, images, programs, address words, passes, binds, code. Its shaders are the
 * user's own; RKFG has none of them. */
struct lsfg_head { uint32_t magic, version, bytes, sum, images, programs, high, code, passes[4], binds, empty, memory, w, h, app; };
/* The file holds one such part for each size of the picture, and one for the Vulkan driver of RKFG Test (app) */
enum { LSFG_MAGIC = 0x344c4b52, OFF_LSFG = 0x100000, LSFG_ROOM = OFF_IMAGES - OFF_LSFG, LSFG_MOST = 0x400000, LSFG_BLOCKS = 0x100 };
int lsfg_open(void *file, uint32_t size, uint32_t w, uint32_t h);  /* keeps it; 1 = usable, 0 damaged, -1 not for this size */
uint32_t lsfg_empty(void);                 /* bytes from OFF_IMAGES that start empty */
/* What lies from OFF_LSFG on: programs, blocks and the tables of both lists' passes. Returns its size. */
uint32_t make_lsfg_data(const struct picture *, uint8_t *to);
uint32_t lsfg_memory(void);
/* for any game: the buffer and the one before it are chosen in the hook, by moving the table addresses noted in spots */
struct any_list;
uint32_t make_lsfg_any(const struct picture *, uint32_t *list, int state, int added, struct any_list *spots);
uint32_t make_lsfg(const struct picture *, uint32_t *list, int state, int buffer, int added); /* 0 = does not fit. state: 0 and 1 in turn; the buffer before this one came before */
