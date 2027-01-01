/* What the generators share: descriptors and the GPU's command words. Works on plain memory only, so it is tested on a PC.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "picture.h"
#include <string.h>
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
void sampler(uint32_t *d, int smooth)
{
    d[0] = 0x92u; d[1] = 0x00fff000u; d[2] = smooth ? 0x09500000u : 0x09000000u; d[3] = 0;
}
static uint32_t alignment(char kind) { return kind == 'T' || kind == 'I' || kind == 'S' ? 32 : 16; }
/* Where a binding lies in its table. The layout the shader compiler (Mesa) uses: first the bindings whose alignment differs from the last one's. */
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
uint32_t *list_clock(uint32_t *w, uint64_t at)
{
    const uint32_t v[8] = {0xc0064900u, 0x30cu << 12 | 5u << 8 | 20u, 0x60000000u, (uint32_t)at, (uint32_t)(at >> 32), 0, 0, 0};
    memcpy(w, v, sizeof v);
    return w + 8;
}
uint32_t *list_begin(const struct picture *p, uint32_t *w, uint32_t *value)
{
    static const uint32_t FRESH[8] = {0xc0065800u, 0, 0xffffffffu, 0xffffffu, 0, 0, 0xa, 1u << 7 | 1u << 8 | 1u << 9}, ONES[2] = {~0u, ~0u};
    const uint64_t mark = p->va + OFF_MARK;
    w = list_clock(list_finish(w, mark, (*value)++), mark + CLOCK);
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
/* The upper half of the memory's address sits inside the programs. */
void place_code(uint32_t *code, const uint32_t *words, uint32_t n, uint64_t va)
{
    for (uint32_t i = 0; i < n; i++) code[words[i]] = (code[words[i]] & 0xffff0000u) | ((uint32_t)(va >> 32) & 0xffff);
}
