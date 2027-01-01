/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../data/network.h"
#include "shared.h"
enum { PLAIN_MOST = 4, EXTRAS = 5 /* ANY_EXTRAS */ };
/* n, w, h: the game's display buffers. extra: the added pictures */
struct picture { uint64_t va, game[8], extra[EXTRAS]; int hdr, n, plain; uint32_t w, h; float guard, blur;
    /* The game draws into a part of its picture only: x, y, w, h; none if w is 0. Then its picture is made large first, into one of
     * ours; that is what is shown, and what the added ones are made from. watch: the lists also note which squares are used */
    uint32_t part[4]; int watch; };
/* The pictures the generators read: the game's own, or the large ones of ours. Their number */
static inline int sources(const struct picture *p, uint64_t to[EXTRAS])
{
    const uint64_t *const all = p->part[2] ? p->extra : p->game;
    const int most = p->part[2] ? EXTRAS : p->n;
    int n = 0;
    while (n < most && n < EXTRAS && all[n]) { to[n] = all[n]; n++; }
    return n;
}
void describe(uint32_t *d, uint64_t at, uint32_t w, uint32_t h, uint32_t layers, uint32_t format, uint32_t tile);
void sampler(uint32_t *d, int smooth);
uint32_t table_place(const char *kind, int count, int binding);
uint32_t *list_begin(const struct picture *, uint32_t *w, uint32_t *value);
uint32_t *list_finish(uint32_t *w, uint64_t mark, uint32_t value);
enum { CLOCK = 16 }; /* from the mark: when the list began and ended */
uint32_t *list_clock(uint32_t *w, uint64_t at); /* the GPU notes the time there once all before it is done */
uint32_t *list_run(uint32_t *w, uint64_t va, const struct program *, uint64_t table, const uint32_t *push, uint32_t gx, uint32_t gy);
/* the same without push words; `same`: the program of the step before */
uint32_t *list_step(uint32_t *w, uint64_t va, const struct program *, uint64_t table, uint32_t gx, uint32_t gy, int same);
void place_code(uint32_t *code, const uint32_t *words, uint32_t n, uint64_t va);
