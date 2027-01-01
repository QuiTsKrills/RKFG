/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
/* The file tools/lsfg/make.py writes: header, block, images, programs, address words, passes, binds, code. Its shaders are the
 * user's own; RKFG has none of them. */
struct lsfg_head { uint32_t magic, version, bytes, sum, images, programs, high, code, passes[4], binds, empty, memory, w, h, app; };
/* The file holds one such part for each size of the picture, and one for the Vulkan driver of RKFG Test (app) */
/* the motion is finished by the programs of data/fsr.h, which lie behind the file's own */
enum { LSFG_MAGIC = 0x344c4b52, OFF_LSFG_CODE = 0, LSFG_CODE = 0x48000, OFF_LSFG_LAST = LSFG_CODE, /* where the network of MihawkGen is with that */ OFF_LSFG = 0xd0000, LSFG_ROOM = 0x150000 - OFF_LSFG /* OFF_FSR_DATA */, LSFG_MOST = 0x400000, LSFG_BLOCKS = 0x300 };
int lsfg_open(void *file, uint32_t size, uint32_t w, uint32_t h);  /* keeps it; 1 = usable, 0 damaged, -1 not for this size */
uint32_t lsfg_empty(void);                 /* bytes from OFF_IMAGES that start empty */
uint32_t make_lsfg_code(const struct picture *, uint8_t *to); /* for OFF_LSFG_CODE. Returns its size, as the next */
/* What lies from OFF_LSFG on: blocks and the tables of both lists' passes. */
uint32_t make_lsfg_data(const struct picture *, uint8_t *to);
uint32_t lsfg_memory(void);
uint64_t lsfg_end(const struct picture *);
uint32_t lsfg_finish(const struct picture *, uint8_t *to, uint32_t *offset); /* the tables of the last steps, fsr.h */
/* for any game: the buffer and the one before it are chosen in the hook, by moving the table addresses noted in spots */
struct any_list;
uint32_t make_lsfg_any(const struct picture *, uint32_t *list, int state, int plan, struct any_list *spots);
