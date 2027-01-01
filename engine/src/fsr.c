/* FSR 3.1 frame interpolation from the finished pictures alone, for any game: its optical flow with a wider first search, a vector for each small
 * square of the added frame, the frame. The last three steps also finish the motion that MihawkGen and LSFG 4 find. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "fsr.h"
#include "moments.h"
#include "../data/fsr.h"
#include <string.h>
#define TILES(x) (((x) + 7) / 8)
enum { R8 = 1, RG16F = 29, RGBA16F = 71 };
struct surface { uint32_t offset, w, h, format; };
static uint32_t end; /* of the images placed so far */
struct block { uint32_t flags, level, levels, dir; float t; uint32_t w, h; float guard; uint32_t rw, rh, pass; float blur; uint32_t mask[2], pad[2]; };
_Static_assert(sizeof(struct block) == FSR_BLOCK, "block");
static struct surface place(uint32_t w, uint32_t h, uint32_t format)
{
    const uint32_t bytes = format == R8 ? 1 : format == RG16F ? 4 : 8;
    const struct surface s = {end, w, h, format};
    end += (((w * bytes + 255) & ~255u) * h + 0xffff) & ~0xffffu;
    return s;
}
/* one pass in the making */
struct plan { const struct picture *p; uint32_t *w; uint32_t value; uint8_t *tables, *blocks, *table; const struct fsr_program *program; };
static uint32_t *entry(struct plan *a, int binding)
{
    const char *kind = a->program->kind;
    const int count = (int)strlen(kind);
    return (uint32_t *)(a->table + table_place(kind, count, binding));
}
static void read_image(struct plan *a, int binding, const struct surface *s)
{
    uint32_t *d = entry(a, binding);
    describe(d, a->p->va + s->offset, s->w, s->h, 1, s->format, 0);
    sampler(d + 20, 0);
}
static void read_smooth(struct plan *a, int binding, const struct surface *s) { read_image(a, binding, s); sampler(entry(a, binding) + 20, 1); }
static void write_image(struct plan *a, int binding, const struct surface *s) { describe(entry(a, binding), a->p->va + s->offset, s->w, s->h, 1, s->format, 0); }
static void buffer(struct plan *a, int binding, uint32_t offset, uint32_t size)
{
    const uint64_t at = a->p->va + offset;
    const uint32_t d[4] = {(uint32_t)at, (uint32_t)(at >> 32) & 0xffff, size, 0x31016facu};
    memcpy(entry(a, binding), d, 16);
}
static void settle(struct plan *a)
{
    static const uint32_t DONE[2] = {0xc0004600u, 0x407u};
    memcpy(a->w, DONE, sizeof DONE);
    a->w = list_finish(a->w + 2, a->p->va + OFF_MARK, a->value++);
}
enum { STEPS = 4, GRID_W = 480, FLOW_W = 960, OWN = 1 + (STEPS - 1) + STEPS + (STEPS - 1) + 1, RECORDS = OWN + 3 * MOMENTS + 3 };
_Static_assert(EXTRAS == ANY_EXTRAS, "pictures");
static struct motion from;
struct record { uint8_t program, pairs; uint32_t gx, gy, table; };
static struct { struct surface luma[2][STEPS], raw[STEPS], guess[STEPS], grid, filled, signs, used; uint32_t w, h, start, tables, blocks, tables_n, blocks_n; struct record record[2][RECORDS]; } y;
static void layout_any(const struct picture *p)
{
    if (y.w == p->w && y.h == p->h && y.start == from.start) return;
    const uint32_t kept = end;
    end = y.start = from.start;
    y.w = p->w; y.h = p->h;
    const uint32_t tall = (FLOW_W * p->h / p->w + 1) & ~1u;
    for (uint32_t l = 0, w = FLOW_W, h = tall; l < STEPS; l++, w = (w + 1) / 2, h = (h + 1) / 2) {
        for (int k = 0; k < 2; k++) y.luma[k][l] = place(w, h, R8);
        y.raw[l] = place(TILES(w), TILES(h), RG16F);
        y.guess[l] = place(TILES(w), TILES(h), RG16F);
    }
    y.grid = place(GRID_W, tall / 2, RGBA16F); /* once: the pictures of a frame are made one after the other */
    y.filled = place(GRID_W, tall / 2, RGBA16F);
    y.signs = place(FLOW_W, tall, R8);
    y.used = place(32, 32, R8); /* the hooks read and clear it */
    y.blocks = end;
    y.tables = y.blocks + ((2 * RECORDS * FSR_BLOCK + 0xfff) & ~0xfffu);
    end = kept;
}
/* A pass with its block, and a table for each pair of the game's pictures if it reads them */
static struct record *note(struct plan *a, struct record **at, int program, struct block b, uint32_t gx, uint32_t gy, int pairs)
{
    struct record *o = (*at)++;
    o->program = (uint8_t)program; o->pairs = (uint8_t)pairs; o->gx = gx; o->gy = gy; o->table = y.tables + y.tables_n * TABLE;
    a->program = &FSR_PROGRAMS[program];
    a->table = a->tables + y.tables_n * TABLE;
    b.pass = (uint32_t)program;
    memcpy(a->blocks + y.blocks_n * FSR_BLOCK, &b, sizeof b);
    for (int i = 0; i < pairs && a->program->kind[0] == 'U'; i++, a->table += TABLE) buffer(a, 0, y.blocks + y.blocks_n * FSR_BLOCK, FSR_BLOCK);
    a->table = a->tables + y.tables_n * TABLE;
    y.tables_n += (uint32_t)pairs;
    y.blocks_n++;
    return o;
}
static void whole_picture(struct plan *a, int binding, uint64_t at)
{
    uint32_t *d = entry(a, binding);
    describe(d, at, a->p->w, a->p->h, 1, a->p->hdr ? 50 : 56, 27);
    if (a->program->kind[binding] == 'S') sampler(d + 20, 1);
}
static uint32_t any_data(const struct picture *p, uint8_t *to, uint32_t *offset)
{
    layout_any(p);
    uint64_t from_game[EXTRAS];
    const int n = sources(p, from_game), pairs = n * n;
    struct plan plan = {p, NULL, 0, to + (y.tables - y.blocks), to, NULL, NULL}, *a = &plan;
    *offset = y.blocks;
    y.tables_n = y.blocks_n = 0;
    if (y.tables - y.blocks + 2 * ((uint32_t)OWN - 1 + pairs + MOMENTS * (2 + ANY_EXTRAS * (uint32_t)pairs) + ANY_EXTRAS * (uint32_t)pairs + (ANY_EXTRAS + 1) * (uint32_t)p->n) * TABLE > FSR_ANY_DATA) return 0;
    memset(to, 0, FSR_ANY_DATA);
    const uint64_t *const shown = p->extra;
    struct block b, c;
    memset(&b, 0, sizeof b);
    b.levels = STEPS;
    b.guard = p->guard;
    b.blur = p->blur;
    b.rw = FLOW_W; b.rh = y.luma[0][0].h;
    for (int k = 0; k < 2; k++) {
        struct record *r = y.record[k];
        c = b; c.w = y.luma[k][0].w; c.h = y.luma[k][0].h;
        note(a, &r, P_LUMA, c, TILES(c.w), TILES(c.h), pairs);
        for (int i = 0; i < pairs; i++, a->table += TABLE) { whole_picture(a, 1, from_game[i / n]); write_image(a, 2, &y.luma[k][0]); }
        for (int l = 0; l + 1 < STEPS; l++) {
            const struct surface *s = &y.luma[k][l + 1];
            c = b; c.level = (uint32_t)l; c.w = s->w; c.h = s->h;
            note(a, &r, P_DOWN, c, TILES(s->w), TILES(s->h), 1);
            read_image(a, 1, &y.luma[k][l]);
            write_image(a, 2, s);
        }
        for (int l = STEPS - 1; l >= 0; l--) {
            c = b; c.level = (uint32_t)l; c.w = y.raw[l].w; c.h = y.raw[l].h;
            if (l < STEPS - 1) {
                note(a, &r, P_SCALE, c, TILES(c.w), TILES(c.h), 1);
                read_image(a, 1, &y.luma[k][l]);
                read_image(a, 2, &y.luma[k ^ 1][l]);
                read_image(a, 3, &y.raw[l + 1]);
                write_image(a, 4, &y.guess[l]);
            } else {
                note(a, &r, P_WIDE, c, c.w, c.h, 1);
                read_image(a, 1, &y.luma[k][l]);
                read_image(a, 2, &y.luma[k ^ 1][l]);
                write_image(a, 3, &y.raw[l]);
                continue;
            }
            note(a, &r, P_SEARCH, c, c.w, c.h, 1);
            read_image(a, 1, &y.luma[k][l]);
            read_image(a, 2, &y.luma[k ^ 1][l]);
            read_image(a, 3, &y.guess[l]);
            write_image(a, 4, &y.raw[l]);
            buffer(a, 5, OFF_FSR_DATA, 64);
        }
        c = b; c.w = y.signs.w; c.h = y.signs.h;
        note(a, &r, P_ANY_SIGNS, c, TILES(c.w), TILES(c.h), 1);
        read_image(a, 1, &y.luma[k][0]);
        read_image(a, 2, &y.luma[k ^ 1][0]);
        read_image(a, 3, &y.raw[0]);
        write_image(a, 4, &y.signs);
        for (int g = 0; g < MOMENTS; g++) {
            c = b; c.w = y.grid.w; c.h = y.grid.h; c.t = MOMENT[g];
            if (from.kind == TWO_FLOWS) { c.rw = p->w; c.rh = p->h; memcpy(&c.mask[1], &from.unit, 4); }
            note(a, &r, from.kind == NET_FLOW ? P_ANY_FIELD_NET : from.kind == TWO_FLOWS ? P_ANY_FIELD_FLOWS : P_ANY_FIELD, c, TILES(c.w), TILES(c.h), 1);
            c.rw = b.rw; c.rh = b.rh;
            read_smooth(a, 1, &y.luma[k][0]);
            read_smooth(a, 2, &y.luma[k ^ 1][0]);
            read_image(a, 3, &y.raw[0]);
            for (int i = 0; i < from.kind; i++) { const struct surface f = {from.image[k][i].offset, from.image[k][i].w, from.image[k][i].h, from.image[k][i].format}; read_smooth(a, 4 + i, &f); }
            write_image(a, 4 + from.kind, &y.grid);
            note(a, &r, P_ANY_FILL, c, TILES(c.w), TILES(c.h), 1);
            read_image(a, 1, &y.grid);
            write_image(a, 2, &y.filled);
            c.w = p->w; c.h = p->h;
            note(a, &r, P_ANY_RESOLVE, c, TILES(c.w), TILES(c.h), pairs * ANY_EXTRAS);
            for (int j = 0; j < pairs * ANY_EXTRAS; j++, a->table += TABLE) {
                whole_picture(a, 1, from_game[j % n]);
                whole_picture(a, 2, from_game[j % pairs / n]);
                read_image(a, 3, &y.filled);
                read_smooth(a, 4, &y.signs);
                whole_picture(a, 5, shown[j / pairs]);
            }
        }
        c = b;
        note(a, &r, P_ANY_COPY, c, TILES(p->w), TILES(p->h), pairs * ANY_EXTRAS);
        for (int j = 0; j < pairs * ANY_EXTRAS; j++, a->table += TABLE) {
            whole_picture(a, 1, from_game[j % pairs / n]);
            read_image(a, 2, &y.raw[0]);
            read_smooth(a, 3, &y.signs);
            whole_picture(a, 4, shown[j / pairs]);
        }
        c = b; c.w = p->w; c.h = p->h; c.level = p->part[0]; c.levels = p->part[1]; c.rw = p->part[2]; c.rh = p->part[3];
        note(a, &r, P_ANY_LARGE, c, TILES(p->w), TILES(p->h), p->n * ANY_EXTRAS);
        for (int j = 0; j < p->n * ANY_EXTRAS; j++, a->table += TABLE) { whole_picture(a, 1, p->game[j % p->n]); whole_picture(a, 2, shown[j / p->n] ? shown[j / p->n] : *shown); }
        note(a, &r, P_ANY_USED, b, TILES((p->w + 7) / 8), TILES((p->h + 7) / 8), p->n);
        for (int j = 0; j < p->n; j++, a->table += TABLE) { whole_picture(a, 1, p->game[j]); write_image(a, 2, &y.used); }
    }
    return y.tables - y.blocks + y.tables_n * TABLE;
}
static const struct motion SELF = {OWN_FLOW, OFF_IMAGES, OFF_FSR_CODE, {{{0}}}, 0};
uint32_t finish_data(const struct picture *p, const struct motion *m, uint8_t *to, uint32_t *offset) { from = *m; return any_data(p, to, offset); }
uint32_t fsr_any_data(const struct picture *p, uint8_t *to, uint32_t *offset) { return finish_data(p, &SELF, to, offset); }
uint64_t finish_end(const struct picture *p, const struct motion *m) { from = *m; layout_any(p); return y.blocks + (uint64_t)FSR_ANY_DATA; }
uint64_t fsr_any_end(const struct picture *p) { return finish_end(p, &SELF); }
static int pictures(const struct picture *p) { int n = 1; while (n < EXTRAS && p->extra[n]) n++; return n; }
/* A frame may only need pictures that are off the screen when the last one of the frame before is on it: with copies that is all but one */
static int available(const struct picture *p, int plan) { return p->part[2] ? pictures(p) >= moments(plan) + 2 : moments(plan) <= (pictures(p) > 2 ? pictures(p) - 1 : pictures(p)); }
int copies_too(const struct picture *p, int plan) { return p->part[2] ? 0 : pictures(p) > 2 && pictures(p) >= moments(plan) + 2; }
static int step_any(struct plan *a, const uint32_t *list, const struct record *r, struct any_list *spots, int after)
{
    const struct fsr_program *f = &FSR_PROGRAMS[r->program];
    if (after) settle(a);
    a->w = list_run(a->w, a->p->va, &(struct program){from.code + f->offset, f->rsrc1, f->rsrc2, f->x, f->y, f->z, 0}, a->p->va + r->table, NULL, r->gx, r->gy);
    if (r->pairs > 1) { /* the table's address is six words from the end */
        if (spots->spots == ANY_SPOTS) return 0;
        spots->at[spots->spots] = (uint16_t)(a->w - list) - 6;
        spots->base[spots->spots] = (uint32_t)(a->p->va + r->table);
        spots->size[spots->spots++] = TABLE;
    }
    return 1;
}
/* What is done with the game's picture before anything else: looking how much of it is used, and making that large. scratch: the first
 * of our pictures is written to by the generator even without an added frame. 0 = no room for the notes */
uint32_t *finish_start(const struct picture *p, const uint32_t *list, uint32_t *w, uint32_t *value, int k, int which, int scratch, struct any_list *spots)
{
    struct plan plan = {p, w, *value, NULL, NULL, NULL, NULL}, *a = &plan;
    if (p->watch) {
        if (!step_any(a, list, &y.record[k][OWN + MOMENTS * 3 + 2], spots, 0)) return 0;
        spots->nth[spots->spots - 1] = NTH_USED;
    }
    if (p->part[2]) {
        const int slot = moments(which) ? moments(which) : scratch;
        if (pictures(p) < slot + 2 || !step_any(a, list, &y.record[k][OWN + MOMENTS * 3 + 1], spots, 0)) return 0;
        spots->nth[spots->spots - 1] = NTH_LARGE;
        spots->slot = (uint8_t)slot;
        spots->copied = 1;
        settle(a);
    }
    *value = a->value;
    return a->w;
}
uint32_t finish_used(void) { return y.used.offset; }
static int rest(struct plan *a, const uint32_t *list, int k, int which, struct any_list *spots)
{
    int good = 1;
    const int count = moments(which);
    for (int j = 0; j < count; j++)
        for (int part = 0; part < 3; part++) {
            good &= step_any(a, list, &y.record[k][OWN + MOMENT_OF[which][j] * 3 + part], spots, 1);
            if (part == 2 && good) spots->nth[spots->spots - 1] = (uint8_t)(j + 1);
        }
    if (copies_too(a->p, which)) { /* needs nothing of the steps before */
        good &= step_any(a, list, &y.record[k][OWN + MOMENTS * 3], spots, 0);
        if (good) spots->nth[spots->spots - 1] = (uint8_t)(count + 1);
        spots->copied = 1;
        spots->slot = (uint8_t)count;
    }
    spots->added = (uint8_t)count;
    return good;
}
uint32_t make_fsr_any(const struct picture *p, uint32_t *list, int k, int which, struct any_list *spots)
{
    struct plan plan = {p, list, 0x1000, NULL, NULL, NULL, NULL}, *a = &plan;
    int good = 1;
    if (!available(p, which)) return 0;
    a->w = list_begin(p, a->w, &a->value);
    if (!(a->w = finish_start(p, list, a->w, &a->value, k, which, 0, spots))) return 0;
    for (int i = 0; i < (which ? OWN : STEPS); i++) good &= step_any(a, list, &y.record[k][i], spots, i > 0); /* without an added frame only its small pictures, for the next */
    good &= rest(a, list, k, which, spots);
    settle(a);
    return good ? (uint32_t)(a->w - list) : 0;
}
uint32_t *finish_first(const struct picture *p, const uint32_t *list, uint32_t *w, int k, struct any_list *spots)
{
    struct plan a = {p, w, 0, NULL, NULL, NULL, NULL};
    return step_any(&a, list, &y.record[k][0], spots, 0) ? a.w : 0;
}
uint32_t *finish_rest(const struct picture *p, const uint32_t *list, uint32_t *w, uint32_t *value, int k, int which, struct any_list *spots)
{
    struct plan a = {p, w, *value, NULL, NULL, NULL, NULL};
    for (int i = 1; i < (which ? OWN : STEPS); i++) if (!step_any(&a, list, &y.record[k][i], spots, 1)) return 0;
    if (!available(p, which) || !rest(&a, list, k, which, spots)) return 0;
    settle(&a);
    *value = a.value;
    return a.w;
}
