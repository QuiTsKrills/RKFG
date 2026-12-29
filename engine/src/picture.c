/* Turns the network's description (data/network.h) into what the GPU reads: one descriptor table per pass and one
 * command list per frame. Works on plain memory only, so it is tested on a PC.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "picture.h"
#include <string.h>
enum { PASSES_N = sizeof PASSES / sizeof *PASSES, PREPARE_PROGRAM = 3, FINAL_PROGRAM = 15, SHARPEN_PROGRAM = 16, BLUR_PROGRAM = 23 };
_Static_assert(OFF_TABLES + 2 * VARIANTS * PASSES_N * TABLE <= OFF_MARK, "tables");
enum { OFF_TABLES2 = (OFF_TABLES + 2 * VARIANTS * PASSES_N * TABLE + 0xfff) & ~0xfff }; /* the same with the second added frame */
_Static_assert(OFF_TABLES2 + 2 * PASSES_N * TABLE <= OFF_MARK, "second tables");
_Static_assert(OFF_LISTS + LISTS * LIST_BYTES <= OFF_UI, "lists");

uint64_t image_at(const struct picture *p, int i) { return p->va + OFF_IMAGES + IMAGES[i].offset; }
void describe(uint32_t *d, uint64_t at, uint32_t w, uint32_t h, uint32_t layers, uint32_t format, uint32_t tile)
{
    d[0] = (uint32_t)(at >> 8);
    d[1] = ((uint32_t)(at >> 40) & 0xff) | format << 20 | ((w - 1) & 3u) << 30;
    d[2] = (w - 1) >> 2 | (h - 1) << 14 | 0x80000000u;
    d[3] = 0xfacu | tile << 20 | (layers > 1 ? 13u : 9u) << 28;
    d[4] = layers > 1 ? layers - 1 : 0;
    d[5] = 0x00400000u;
    d[6] = d[7] = 0;
}
/* ref: an image of ours, or -1 the last game frame, -2 this one, -3 the added one, -20... textures of the game */
static void describe_ref(const struct picture *p, uint32_t *d, int ref, int buffer)
{
    if (ref >= -3 && ref < 0) {
        const uint64_t at = ref == -1 ? p->game[1 - buffer] : ref == -2 ? p->game[buffer] : p->extra;
        describe(d, at, 3840, 2160, 1, p->hdr ? 50 : 56, 27);
    } else if (ref <= -20) {
        const struct texture *t = &p->from_game[-20 - ref];
        if (t->at) memcpy(d, t->words, sizeof t->words);
        else describe(d, image_at(p, BLACK), IMAGES[BLACK].w, IMAGES[BLACK].h, 1, 20, IMAGES[BLACK].tile);
    } else {
        const struct image *m = &IMAGES[ref];
        const uint32_t layers = m->format >> 16, format = m->format & 0xffff;
        describe(d, image_at(p, ref), m->w, m->h, layers ? layers : 1, p->hdr && format == 56 ? 50 : format, m->tile);
    }
}
void sampler(uint32_t *d, int smooth)
{
    d[0] = 0x92u; d[1] = 0x00fff000u; d[2] = smooth ? 0x09500000u : 0x09000000u; d[3] = 0;
}
static uint32_t alignment(char kind) { return kind == 'T' || kind == 'I' || kind == 'S' ? 32 : 16; }
/* The layout the shader compiler (Mesa) uses: first the bindings whose alignment differs from the last one's. */
void make_table(const struct picture *p, uint32_t *table, int pass, int buffer)
{
    const struct pass *q = &PASSES[pass];
    const uint32_t first = q->count && alignment(q->kind[q->count - 1]) == 32 ? 16 : 32;
    uint32_t at = 0;
    for (int round = 0; round < 2; round++)
        for (int i = 0; i < q->count; i++) {
            const char kind = q->kind[i];
            const int ref = q->ref[i];
            if ((round == 0) != (alignment(kind) == first)) continue;
            if (alignment(kind) == 32) at = (at + 31) & ~31u;
            uint32_t *d = table + at / 4;
            if (kind == 'U' || kind == 'B') {
                const uint64_t a = kind == 'U' ? p->va + OFF_CONST + (uint64_t)(-100 - ref) * 48 : ref >= 0 ? image_at(p, ref) : p->va + OFF_UI;
                d[0] = (uint32_t)a;
                d[1] = (uint32_t)(a >> 32) & 0xffff;
                d[2] = kind == 'U' ? 48 : ref >= 0 ? IMAGES[ref].size : 4096;
                d[3] = 0x31016facu;
                at += 16;
            } else if (kind == 'P') {
                const uint32_t edge = ref == 2 ? 2 : 6;
                d[0] = edge | edge << 3 | edge << 6;
                d[1] = 0x00fff000u;
                d[2] = 0x09500000u;
                d[3] = ref == 1 ? 2u << 30 : 0;
                at += 16;
            } else {
                describe_ref(p, d, ref, buffer);
                if (kind == 'S') { d[20] = 0x92u; d[21] = 0x00fff000u; d[22] = 0x09500000u; }
                at += kind == 'I' ? 32 : kind == 'T' ? 64 : 96;
            }
        }
}
/* Where a binding lies in its table */
uint32_t table_place(const char *kind, int count, int binding)
{
    const uint32_t first = count && alignment(kind[count - 1]) == 32 ? 16 : 32;
    uint32_t at = 0;
    for (int round = 0; round < 2; round++)
        for (int i = 0; i < count; i++) {
            if ((round == 0) != (alignment(kind[i]) == first)) continue;
            if (alignment(kind[i]) == 32) at = (at + 31) & ~31u;
            if (i == binding) return at;
            at += kind[i] == 'I' ? 32 : kind[i] == 'T' ? 64 : kind[i] == 'S' ? 96 : 16;
        }
    return at;
}
/* GPU command words */
static uint32_t *set(uint32_t *w, uint32_t reg, int n, const uint32_t *v)
{
    w[0] = 0xc0007600u | (uint32_t)n << 16;
    w[1] = (reg - 0xb000u) / 4;
    for (int i = 0; i < n; i++) w[2 + i] = v ? v[i] : 0;
    return w + 2 + n;
}
/* All work before this point ends and reaches memory: the GPU writes `value` when it has, and waits to see it. */
uint32_t *list_finish(uint32_t *w, uint64_t mark, uint32_t value)
{
    const uint32_t v[15] = {0xc0064900u, 0x30cu << 12 | 5u << 8 | 20u, 0x20000000u, (uint32_t)mark, (uint32_t)(mark >> 32), value, 0, 0,
                            0xc0053c00u, 3u | 1u << 4, (uint32_t)mark, (uint32_t)(mark >> 32), value, 0xffffffffu, 4};
    memcpy(w, v, sizeof v);
    return w + 15;
}
uint32_t *list_begin(const struct picture *p, uint32_t *w, uint32_t *value)
{
    static const uint32_t FRESH[8] = {0xc0065800u, 0, 0xffffffffu, 0xffffffu, 0, 0, 0xa, 1u << 7 | 1u << 8 | 1u << 9}, ONES[2] = {~0u, ~0u};
    const uint64_t mark = p->va + OFF_MARK;
    w = list_finish(w, mark, (*value)++);
    memcpy(w, FRESH, sizeof FRESH);
    w += 8;
    w = set(w, 0xb810, 3, 0);
    w = set(w, 0xb854, 1, 0);
    w = set(w, 0xb8a0, 1, 0);
    w = set(w, 0xb858, 2, ONES);
    w = set(w, 0xb864, 2, 0);
    return set(w, 0xb890, 4, 0);
}
/* One program over gx by gy groups; `user`: its push words, or none. Does not wait. */
uint32_t *list_run(uint32_t *w, uint64_t va, const struct program *g, uint64_t table, const uint32_t *push, uint32_t gx, uint32_t gy)
{
    const uint64_t code = va + g->offset;
    const uint32_t size[3] = {g->x, g->y, g->z}, where[2] = {(uint32_t)(code >> 8), (uint32_t)(code >> 40)}, how[2] = {g->rsrc1, g->rsrc2};
    uint32_t user[16] = {0, 0, (uint32_t)table};
    for (uint32_t j = 0; j < g->push; j++) user[3 + j] = push[j];
    w = set(w, 0xb81c, 3, size);
    w = set(w, 0xb830, 2, where);
    w = set(w, 0xb848, 2, how);
    w = set(w, 0xb900, 3 + (int)g->push, user);
    const uint32_t go[5] = {0xc0031500u, gx, gy, 1, 0x8041u};
    memcpy(w, go, sizeof go);
    return w + 5;
}
uint32_t *list_step(uint32_t *w, uint64_t va, const struct program *g, uint64_t table, uint32_t gx, uint32_t gy, int same)
{
    if (!same) return list_run(w, va, g, table, NULL, gx, gy);
    const uint32_t low = (uint32_t)table, go[5] = {0xc0031500u, gx, gy, 1, 0x8041u};
    w = set(w, 0xb908, 1, &low);
    memcpy(w, go, sizeof go);
    return w + 5;
}
/* third: 0 = one added frame, 1 or 2 = the first or second of two: which guard. time: where between the two frames of the
 * game, for the passes that work it out; 0 = the middle, as stored */
static uint32_t *emit(const struct picture *p, uint32_t *w, int i, uint64_t table, uint32_t *value, float time, int third)
{
    static const uint32_t FLUSH[2] = {0xc0004600u, 0x407u};
    const struct pass *q = &PASSES[i];
    struct program g = PROGRAMS[q->program];
    uint32_t push[8];
    for (int j = 0; j < 8; j++) push[j] = q->push[j] == 0xEEEE0001u ? p->from_game[VECTORS].w : q->push[j] == 0xEEEE0002u ? p->from_game[VECTORS].h : q->push[j];
    if (q->program == GUARD_PROGRAM) { g.offset = OFF_GUARD + (uint32_t)third * GUARD_ROOM; g.rsrc1 = GUARD_RSRC1[third]; g.rsrc2 = GUARD_RSRC2; }
    const int slot = time <= 0 ? -1 : q->program == PREPARE_PROGRAM ? 3 : q->program == FINAL_PROGRAM ? 5 : -1;
    if (slot >= 0) memcpy(&push[slot], &time, 4);
    w = list_run(w, p->va, &g, table, push, q->x, q->y);
    memcpy(w, FLUSH, sizeof FLUSH);
    return list_finish(w + 2, p->va + OFF_MARK, (*value)++);
}
/* For the other generator: only the passes that count what each depth texture holds */
uint32_t *list_depth(const struct picture *p, uint32_t *w, int buffer, uint32_t *value)
{
    for (int i = 0; i < PASSES_N; i++)
        if (PASSES[i].program == 17 || PASSES[i].program == 18 || PASSES[i].program == 27)
            w = emit(p, w, i, p->va + OFF_TABLES + (uint64_t)(buffer * VARIANTS * PASSES_N + i) * TABLE, value, 0, 0);
    return w;
}
uint32_t make_list(const struct picture *p, uint32_t *list, int buffer, int variant)
{
    uint32_t value = 0x1000, *w = list_begin(p, list, &value);
    for (int i = 0; i < PASSES_N; i++) w = emit(p, w, i, p->va + OFF_TABLES + (uint64_t)((buffer * VARIANTS + variant) * PASSES_N + i) * TABLE, &value, 0, 0);
    return (uint32_t)(w - list);
}
static int writes_added(const struct pass *q) { for (int i = 0; i < q->count; i++) if (q->ref[i] == -3) return 1; return 0; }
/* The network runs twice, for a third and two thirds of the way; what it reads of the two frames is worked out once. */
uint32_t make_list2(const struct picture *p, uint32_t *list, int buffer)
{
    uint32_t value = 0x1000, *w = list_begin(p, list, &value);
    int first = 0, last = 0;
    while (PASSES[first].program != PREPARE_PROGRAM) first++;
    for (int i = 0; i < PASSES_N; i++) if (PASSES[i].program <= SHARPEN_PROGRAM) last = i;
    const uint64_t one = p->va + OFF_TABLES + (uint64_t)(buffer * VARIANTS * PASSES_N) * TABLE, two = p->va + OFF_TABLES2 + (uint64_t)(buffer * PASSES_N) * TABLE;
    for (int i = 0; i < PASSES_N; i++) {
        const struct pass *q = &PASSES[i];
        if (q->program == BLUR_PROGRAM) continue; /* does nothing while blur is off */
        w = emit(p, w, i, one + (uint64_t)i * TABLE, &value, 1.0f / 3, 1);
        if (i == last) for (int j = first; j <= last; j++) w = emit(p, w, j, two + (uint64_t)j * TABLE, &value, 2.0f / 3, 2);
        else if (i > last && writes_added(q)) w = emit(p, w, i, two + (uint64_t)i * TABLE, &value, 0, 2);
    }
    return (uint32_t)(w - list);
}
/* The upper half of the memory's address sits inside the programs. */
void place_code(uint32_t *code, const uint32_t *words, uint32_t n, uint64_t va)
{
    for (uint32_t i = 0; i < n; i++) code[words[i]] = (code[words[i]] & 0xffff0000u) | ((uint32_t)(va >> 32) & 0xffff);
}
int table_count(void) { return (OFF_TABLES2 - OFF_TABLES) / TABLE + 1 + 2 * PASSES_N; }
void make_tables(const struct picture *p, uint8_t *to)
{
    for (int k = 0; k < 2; k++) for (int h = 0; h < VARIANTS; h++) for (int i = 0; i < PASSES_N; i++)
        make_table(p, (uint32_t *)(to + (size_t)((k * VARIANTS + h) * PASSES_N + i) * TABLE), i, k);
    struct picture second = *p;
    second.extra = p->extra2 ? p->extra2 : p->extra;
    for (int k = 0; k < 2; k++) for (int i = 0; i < PASSES_N; i++) make_table(&second, (uint32_t *)(to + (OFF_TABLES2 - OFF_TABLES) + (size_t)(k * PASSES_N + i) * TABLE), i, k);
}
