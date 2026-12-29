/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../data/network.h"
#include "../data/guard.h"
#include "shared.h"
enum { VECTORS, DEPTH, HUD, OTHER_DEPTH = 6, TEXTURES }; /* textures of the game, numbered as the passes name them */
struct texture { uint64_t at; uint32_t w, h, count, words[8]; };
enum { BUFFERS_MOST = 8, PLAIN_MOST = 4 };
/* n, w, h: the game's display buffers; 0 = two of 3840x2160. plain: nothing but them is known of the game */
struct picture { uint64_t va, game[BUFFERS_MOST], extra, extra2, extra3; int hdr, n, plain; uint32_t w, h; struct texture from_game[TEXTURES]; };
uint64_t image_at(const struct picture *, int);
void make_table(const struct picture *, uint32_t *table, int pass, int buffer);
int table_count(void);
void make_tables(const struct picture *, uint8_t *to);
uint32_t make_list2(const struct picture *, uint32_t *list, int buffer); /* two added frames */
uint32_t make_list(const struct picture *, uint32_t *list, int buffer, int variant);
/* the parts, for fsr.c */
void describe(uint32_t *d, uint64_t at, uint32_t w, uint32_t h, uint32_t layers, uint32_t format, uint32_t tile);
void sampler(uint32_t *d, int smooth);
uint32_t table_place(const char *kind, int count, int binding);
uint32_t *list_begin(const struct picture *, uint32_t *w, uint32_t *value);
uint32_t *list_finish(uint32_t *w, uint64_t mark, uint32_t value);
uint32_t *list_run(uint32_t *w, uint64_t va, const struct program *, uint64_t table, const uint32_t *push, uint32_t gx, uint32_t gy);
/* the same without push words; `same`: the program of the step before */
uint32_t *list_step(uint32_t *w, uint64_t va, const struct program *, uint64_t table, uint32_t gx, uint32_t gy, int same);
uint32_t *list_depth(const struct picture *, uint32_t *w, int buffer, uint32_t *value);
void place_code(uint32_t *code, const uint32_t *words, uint32_t n, uint64_t va);
