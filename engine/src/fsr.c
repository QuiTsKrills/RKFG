/* FSR 3.1 frame interpolation: the passes of a frame, their tables and blocks. The game's motion and depth are carried to
 * the added frame's time, an optical flow of the two pictures fills in what they do not know, and the last pass puts the frame
 * together. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "fsr.h"
#include "any.h"
#include "../data/fsr.h"
#include <string.h>
_Static_assert(OFF_FSR_TABLES + FSR_TABLES_SIZE <= OFF_FSR_DATA, "tables");
_Static_assert(OFF_FSR_BLOCKS + FSR_BLOCKS_SIZE <= OFF_IMAGES, "blocks");
enum { R8 = 1, RG16F = 29, RGBA16F = 71, FLOWS = 3, LEVELS = 10, FIELD_W = 1280, FIELD_H = 720 };
struct surface { uint32_t offset, w, h, format; };
static struct {
    struct surface luma[2][FLOWS], raw[FLOWS], top, guess[FLOWS], flow[2], motion[2], field[2][LEVELS];
    uint32_t keys, keys_size, flow_keys, flow_keys_size, end;
} m;
struct block { uint32_t flags, level, levels, dir; float t; uint32_t w, h, unused, rw, rh, pass, mask[3], pad[2]; };
_Static_assert(sizeof(struct block) == FSR_BLOCK, "block");
/* its rules in use: HUD, fuller holes, shadows and the car; and: vectors are there, frame B is this one */
enum { RULES = 4 | 32 | 512 | 1 << 18 | 1 << 20 | 1 << 21 | 1 << 27 | 1 << 28 | 1 << 29, TEN_BITS = 128 };

static struct surface place(uint32_t w, uint32_t h, uint32_t format)
{
    const uint32_t bytes = format == R8 ? 1 : format == RG16F ? 4 : 8;
    const struct surface s = {m.end, w, h, format};
    m.end += (((w * bytes + 255) & ~255u) * h + 0xffff) & ~0xffffu;
    return s;
}
static void layout(void)
{
    if (m.end) return;
    m.end = OFF_IMAGES;
    for (uint32_t l = 0, w = 480, h = 270; l < FLOWS; l++, w = (w + 1) / 2, h = (h + 1) / 2) {
        for (int k = 0; k < 2; k++) m.luma[k][l] = place(w, h, R8);
        m.raw[l] = place((w + 7) / 8, (h + 7) / 8, RG16F);
        m.guess[l] = place((w + 7) / 8, (h + 7) / 8, RG16F);
        if (l == FLOWS - 1) m.top = place((w + 7) / 8, (h + 7) / 8, RG16F);
    }
    for (int g = 0; g < 2; g++) m.flow[g] = place(60, 34, RG16F);
    /* above: small, empty at the start */
    m.keys = m.end;
    m.keys_size = FIELD_W * FIELD_H * 4 * 2;
    m.flow_keys = m.keys + m.keys_size;
    m.flow_keys_size = 60 * 34 * 4 * 2;
    m.end = (m.flow_keys + m.flow_keys_size + 0xffff) & ~0xffffu;
    for (int k = 0; k < 2; k++) m.motion[k] = place(FIELD_W, FIELD_H, RGBA16F);
    for (int g = 0; g < 2; g++)
        for (uint32_t l = 1, w = FIELD_W, h = FIELD_H; l < LEVELS; l++, w = (w + 1) / 2, h = (h + 1) / 2) m.field[g][l] = place(w, h, RGBA16F);
}
uint64_t fsr_end(void) { layout(); return m.end; }
uint64_t fsr_small(void) { layout(); return m.keys - OFF_IMAGES; }
void fsr_start(uint32_t tags[256])
{
    /* no frame has its data yet; counters and votes at zero */
    for (int i = 0; i < 256; i++) tags[i] = (i >= 4 && i <= 11) || i == 15 || (i >= 23 && i <= 30 && i != 28) || (i >= 227 && i <= 232) ? 0 : ~0u;
}

/* one pass in the making */
struct plan { const struct picture *p; uint32_t *w; uint32_t value; struct fsr_out *out; int kind, n; uint8_t *table; const struct fsr_program *program; };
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
static void screen(struct plan *a, int binding, uint64_t at)
{
    uint32_t *d = entry(a, binding);
    describe(d, at, 3840, 2160, 1, a->p->hdr ? 50 : 56, 27);
    if (a->program->kind[binding] == 'S') sampler(d + 20, 1);
}
static void game_image(struct plan *a, int binding, int which)
{
    uint32_t *d = entry(a, binding);
    memcpy(d, a->p->from_game[which].words, 32);
    sampler(d + 20, 0);
}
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
/* Starts a pass; what it reads and writes follows. `after`: it has to wait for the passes before it. */
static void pass(struct plan *a, int program, struct block b, uint32_t gx, uint32_t gy, int after)
{
    const uint32_t index = (uint32_t)(a->kind * FSR_PASSES + a->n);
    a->program = &FSR_PROGRAMS[program];
    a->table = a->out->tables + index * TABLE;
    memset(a->table, 0, TABLE);
    b.pass = (uint32_t)program;
    memcpy(a->out->blocks + index * FSR_BLOCK, &b, sizeof b);
    if (after) settle(a);
    const struct program g = {OFF_FSR_CODE + a->program->offset, a->program->rsrc1, a->program->rsrc2, a->program->x, a->program->y, a->program->z, 0};
    a->w = list_run(a->w, a->p->va, &g, a->p->va + OFF_FSR_TABLES + index * TABLE, NULL, gx, gy);
    if (a->program->kind[0] == 'U') buffer(a, 0, OFF_FSR_BLOCKS + index * FSR_BLOCK, FSR_BLOCK);
    a->n++;
}
#define TILES(x) (((x) + 7) / 8)
static void next_luma(struct plan *a, struct block b, int k, int l, int after)
{
    const struct surface *to = &m.luma[k][l + 1];
    b.level = (uint32_t)l; b.w = to->w; b.h = to->h;
    pass(a, P_DOWN, b, TILES(to->w), TILES(to->h), after);
    read_image(a, 1, &m.luma[k][l]);
    write_image(a, 2, to);
}
static void search_flow(struct plan *a, struct block b, int k, int l, int after)
{
    b.dir = 0; b.level = (uint32_t)l; b.w = m.raw[l].w; b.h = m.raw[l].h;
    pass(a, P_SEARCH, b, b.w, b.h, after);
    read_image(a, 1, &m.luma[k][l]);
    read_image(a, 2, &m.luma[k ^ 1][l]);
    read_image(a, 3, l < FLOWS - 1 ? &m.guess[l] : &m.top);
    write_image(a, 4, &m.raw[l]);
    buffer(a, 5, OFF_FSR_DATA, 64);
}
static void scale_flow(struct plan *a, struct block b, int k, int l, int after)
{
    b.dir = 0; b.level = (uint32_t)l; b.w = m.raw[l].w; b.h = m.raw[l].h;
    pass(a, P_SCALE, b, (b.w + 3) / 4, (b.h + 3) / 4, after);
    read_image(a, 1, &m.luma[k][l + 1]);
    read_image(a, 2, &m.luma[k ^ 1][l + 1]);
    read_image(a, 3, &m.raw[l + 1]);
    write_image(a, 4, &m.guess[l]);
    buffer(a, 5, OFF_FSR_DATA, 64);
}
uint32_t make_fsr(const struct picture *p, uint32_t *list, struct fsr_out *out, int k, int added, uint32_t *number)
{
    layout();
    struct plan plan = {p, list, 0x1000, out, (added - 1) * 2 + k, 0, NULL, NULL}, *a = &plan;
    struct block b;
    memset(&b, 0, sizeof b);
    b.flags = RULES | (p->hdr ? TEN_BITS : 0);
    b.levels = FLOWS;
    b.rw = p->from_game[VECTORS].w;
    b.rh = p->from_game[VECTORS].h;
    const uint32_t two = (uint32_t)added, fw = TILES(m.raw[0].w), fh = TILES(m.raw[0].h);
    const float first = added == 2 ? 1.0f / 3 : .5f;
    a->w = list_begin(p, a->w, &a->value);
    *number = (uint32_t)(a->w - list);
    a->w = list_finish(a->w, p->va + OFF_FSR_TAGS + 240 * 4, 0); /* the frame's number, for the passes */
    a->w = list_finish(a->w, p->va + OFF_MARK, a->value++);
    a->w = list_depth(p, a->w, k, &a->value); /* our own count of which depth is alive */
    struct block f = b;
    f.w = FIELD_W; f.h = FIELD_H; f.dir = two;
    /* the game's motion and depth, made even; the fields cleared; the new picture small; the flow's keys; the HUD's boxes */
    pass(a, P_PREP, f, FIELD_W / 8, FIELD_H / 8, 0);
    game_image(a, 1, VECTORS);
    game_image(a, 2, DEPTH);
    write_image(a, 3, &m.motion[k]);
    write_image(a, 4, &m.field[0][1]);
    write_image(a, 5, &m.field[1][1]);
    buffer(a, 6, m.keys, m.keys_size);
    buffer(a, 7, OFF_FSR_TAGS, 1024);
    struct block c = b;
    c.w = 480; c.h = 270;
    pass(a, P_LUMA, c, 60, TILES(270), 0);
    screen(a, 1, p->game[k]);
    write_image(a, 2, &m.luma[k][0]);
    struct block o = b;
    o.dir = two; o.w = m.raw[0].w; o.h = m.raw[0].h; o.t = first;
    pass(a, P_OF_CLEAR, o, fw, fh, 0);
    read_image(a, 1, &m.raw[0]);
    buffer(a, 2, m.flow_keys, m.flow_keys_size);
    write_image(a, 3, &m.flow[0]);
    write_image(a, 4, &m.flow[1]);
    pass(a, P_HUD0, b, 1, 1, 0);
    screen(a, 1, p->game[k ^ 1]);
    screen(a, 2, p->game[k]);
    buffer(a, 3, OFF_FSR_TAGS, 1024);
    buffer(a, 4, OFF_FSR_ZERO, 256);
    /* motion carried to the added frame's time: the nearest wins */
    f.t = first;
    pass(a, P_SKEYS, f, FIELD_W / 8, FIELD_H / 8, 1);
    read_image(a, 1, &m.motion[k]);
    buffer(a, 2, m.keys, m.keys_size);
    next_luma(a, b, k, 0, 0);
    pass(a, P_HUD1, b, 128, 1, 0);
    screen(a, 1, p->game[k ^ 1]);
    screen(a, 2, p->game[k]);
    buffer(a, 3, OFF_FSR_TAGS, 1024);
    pass(a, P_SWRITE, f, FIELD_W / 8, FIELD_H / 8, 1);
    read_image(a, 1, &m.motion[k]);
    buffer(a, 2, m.keys, m.keys_size);
    write_image(a, 3, &m.field[0][1]);
    write_image(a, 4, &m.field[1][1]);
    next_luma(a, b, k, 1, 0);
    /* holes in the field are filled from its smaller sizes; beside that the flow of the pictures, coarse to fine */
    for (int half = 0; half < 2; half++) {
        const int from = half ? 5 : 1;
        for (int g = 0; g < added; g++) {
            pass(a, P_DOWN4, b, TILES(m.field[0][from + 1].w), TILES(m.field[0][from + 1].h), g == 0);
            read_image(a, 1, &m.field[g][from]);
            for (int i = 1; i <= 4; i++) write_image(a, 1 + i, &m.field[g][from + i]);
        }
        if (half) scale_flow(a, b, k, 1, 0); else search_flow(a, b, k, 2, 0);
    }
    for (int step = 0; step < 8; step++) {
        const int l = 8 - step;
        for (int g = 0; g < added; g++) {
            struct block u = b;
            u.rw = m.field[0][l].w; u.rh = m.field[0][l].h;
            pass(a, P_UP, u, TILES(u.rw), TILES(u.rh), g == 0);
            write_image(a, 1, &m.field[g][l]);
            write_image(a, 2, &m.field[g][l + 1]);
        }
        if (step == 0) search_flow(a, b, k, 1, 0);
        else if (step == 1) scale_flow(a, b, k, 0, 0);
        else if (step == 2) search_flow(a, b, k, 0, 0);
        else if (step == 3) {
            pass(a, P_OF_SCATTER, o, fw, fh, 0);
            read_image(a, 1, &m.raw[0]);
            read_image(a, 2, &m.luma[k][0]);
            read_image(a, 3, &m.luma[k ^ 1][0]);
            buffer(a, 4, m.flow_keys, m.flow_keys_size);
            write_image(a, 5, &m.guess[0]);
        } else if (step == 4) {
            pass(a, P_OF_RESOLVE, o, fw, fh, 0);
            read_image(a, 1, &m.guess[0]);
            buffer(a, 2, m.flow_keys, m.flow_keys_size);
            write_image(a, 3, &m.flow[0]);
            write_image(a, 4, &m.flow[1]);
        }
    }
    for (int g = 0; g < added; g++) {
        struct block r = b;
        r.w = 3840; r.h = 2160; r.dir = (uint32_t)g; r.t = g ? 2.0f / 3 : first;
        pass(a, P_RESOLVE, r, 480, 270, g == 0);
        screen(a, 1, p->game[k ^ 1]);
        screen(a, 2, p->game[k]);
        read_smooth(a, 3, &m.flow[g]);
        read_image(a, 4, &m.field[g][1]);
        read_image(a, 5, &m.motion[k ^ 1]);
        read_image(a, 6, &m.motion[k]);
        buffer(a, 7, OFF_FSR_TAGS, 1024);
        screen(a, 8, g ? p->extra2 : p->extra);
        buffer(a, 9, OFF_FSR_ZERO, 256);
    }
    settle(a);
    return (uint32_t)(a->w - list);
}

/* ---- from finished pictures alone: the flow in five sizes, a vector for each small square of the added frame, the frame */
enum { STEPS = 5, GRID_W = 480, FLOW_W = 960, SHOWN = 9, OWN = 1 + (STEPS - 1) + STEPS + (STEPS - 1), RECORDS = OWN + 3 * SHOWN };
/* the added pictures of each plan: the moment, and which of the pictures it goes to */
static const struct { uint8_t plan, picture; float t; } SHOW[SHOWN] = {{PLAN_HALF, 0, .5f}, {PLAN_LATE, 0, 2.f / 3}, {PLAN_THIRDS, 0, 1.f / 3}, {PLAN_THIRDS, 1, 2.f / 3},
    {PLAN_QUARTERS2, 0, .25f}, {PLAN_QUARTERS2, 1, .75f}, {PLAN_QUARTERS3, 0, .25f}, {PLAN_QUARTERS3, 1, .5f}, {PLAN_QUARTERS3, 2, .75f}};
struct record { uint8_t program, pairs; uint32_t gx, gy, table; };
static struct { struct surface luma[2][STEPS], raw[STEPS], guess[STEPS], grid[ANY_EXTRAS], filled[ANY_EXTRAS]; uint32_t w, h, tables, blocks, tables_n, blocks_n; struct record record[2][RECORDS]; } y;
static void layout_any(const struct picture *p)
{
    if (y.w == p->w && y.h == p->h) return;
    const uint32_t kept = m.end;
    m.end = OFF_IMAGES;
    y.w = p->w; y.h = p->h;
    const uint32_t tall = (FLOW_W * p->h / p->w + 1) & ~1u;
    for (uint32_t l = 0, w = FLOW_W, h = tall; l < STEPS; l++, w = (w + 1) / 2, h = (h + 1) / 2) {
        for (int k = 0; k < 2; k++) y.luma[k][l] = place(w, h, R8);
        y.raw[l] = place(TILES(w), TILES(h), RG16F);
        y.guess[l] = place(TILES(w), TILES(h), RG16F);
    }
    for (int i = 0; i < ANY_EXTRAS; i++) { y.grid[i] = place(GRID_W, tall / 2, RGBA16F); y.filled[i] = place(GRID_W, tall / 2, RGBA16F); }
    y.blocks = m.end;
    y.tables = y.blocks + ((2 * RECORDS * FSR_BLOCK + 0xfff) & ~0xfffu);
    m.end = kept;
}
/* A pass with its block, and a table for each pair of the game's pictures if it reads them */
static struct record *note(struct plan *a, struct record **at, int program, struct block b, uint32_t gx, uint32_t gy, int pairs)
{
    struct record *o = (*at)++;
    o->program = (uint8_t)program; o->pairs = (uint8_t)pairs; o->gx = gx; o->gy = gy; o->table = y.tables + y.tables_n * TABLE;
    a->program = &FSR_PROGRAMS[program];
    a->table = a->out->tables + y.tables_n * TABLE;
    b.pass = (uint32_t)program;
    memcpy(a->out->blocks + y.blocks_n * FSR_BLOCK, &b, sizeof b);
    for (int i = 0; i < pairs; i++, a->table += TABLE) buffer(a, 0, y.blocks + y.blocks_n * FSR_BLOCK, FSR_BLOCK);
    a->table = a->out->tables + y.tables_n * TABLE;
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
uint32_t fsr_any_data(const struct picture *p, uint8_t *to, uint32_t *offset)
{
    layout_any(p);
    const int pairs = p->n * p->n;
    struct fsr_out out = {to + (y.tables - y.blocks), to};
    struct plan plan = {p, NULL, 0, &out, 0, 0, NULL, NULL}, *a = &plan;
    *offset = y.blocks;
    y.tables_n = y.blocks_n = 0;
    if (y.tables - y.blocks + 2 * (OWN - 1 + pairs + SHOWN * (2 + (uint32_t)pairs)) * TABLE > FSR_ANY_DATA) return 0;
    memset(to, 0, FSR_ANY_DATA);
    const uint64_t shown[ANY_EXTRAS] = {p->extra, p->extra2, p->extra3};
    struct block b, c;
    memset(&b, 0, sizeof b);
    b.levels = STEPS;
    b.rw = FLOW_W; b.rh = y.luma[0][0].h;
    for (int k = 0; k < 2; k++) {
        struct record *r = y.record[k];
        c = b; c.w = y.luma[k][0].w; c.h = y.luma[k][0].h;
        note(a, &r, P_LUMA, c, TILES(c.w), TILES(c.h), pairs);
        for (int i = 0; i < pairs; i++, a->table += TABLE) { whole_picture(a, 1, p->game[i / p->n]); write_image(a, 2, &y.luma[k][0]); }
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
                note(a, &r, P_SCALE, c, (c.w + 3) / 4, (c.h + 3) / 4, 1);
                read_image(a, 1, &y.luma[k][l + 1]);
                read_image(a, 2, &y.luma[k ^ 1][l + 1]);
                read_image(a, 3, &y.raw[l + 1]);
                write_image(a, 4, &y.guess[l]);
                buffer(a, 5, OFF_FSR_DATA, 64);
            }
            note(a, &r, P_SEARCH, c, c.w, c.h, 1);
            read_image(a, 1, &y.luma[k][l]);
            read_image(a, 2, &y.luma[k ^ 1][l]);
            read_image(a, 3, &y.guess[l]);
            write_image(a, 4, &y.raw[l]);
            buffer(a, 5, OFF_FSR_DATA, 64);
        }
        for (int i = 0; i < SHOWN; i++) {
            const int g = SHOW[i].picture;
            c = b; c.w = y.grid[g].w; c.h = y.grid[g].h; c.t = SHOW[i].t;
            note(a, &r, P_ANY_FIELD, c, TILES(c.w), TILES(c.h), 1);
            read_smooth(a, 1, &y.luma[k][0]);
            read_smooth(a, 2, &y.luma[k ^ 1][0]);
            read_image(a, 3, &y.raw[0]);
            write_image(a, 4, &y.grid[g]);
            note(a, &r, P_ANY_FILL, c, TILES(c.w), TILES(c.h), 1);
            read_image(a, 1, &y.grid[g]);
            write_image(a, 2, &y.filled[g]);
            c.w = p->w; c.h = p->h;
            note(a, &r, P_ANY_RESOLVE, c, TILES(c.w), TILES(c.h), pairs);
            for (int j = 0; j < pairs; j++, a->table += TABLE) {
                whole_picture(a, 1, p->game[j % p->n]);
                whole_picture(a, 2, p->game[j / p->n]);
                read_image(a, 3, &y.filled[g]);
                whole_picture(a, 4, shown[g]);
            }
        }
    }
    return y.tables - y.blocks + y.tables_n * TABLE;
}
uint64_t fsr_any_end(const struct picture *p) { layout_any(p); return y.blocks + (uint64_t)FSR_ANY_DATA; }
static int step_any(struct plan *a, const uint32_t *list, const struct record *r, struct any_list *spots, int after)
{
    const struct fsr_program *f = &FSR_PROGRAMS[r->program];
    if (after) settle(a);
    a->w = list_run(a->w, a->p->va, &(struct program){OFF_FSR_CODE + f->offset, f->rsrc1, f->rsrc2, f->x, f->y, f->z, 0}, a->p->va + r->table, NULL, r->gx, r->gy);
    if (r->pairs > 1) { /* the table's address is six words from the end */
        if (spots->spots == ANY_SPOTS) return 0;
        spots->at[spots->spots] = (uint32_t)(a->w - list) - 6;
        spots->base[spots->spots] = (uint32_t)(a->p->va + r->table);
        spots->size[spots->spots++] = TABLE;
    }
    return 1;
}
uint32_t make_fsr_any(const struct picture *p, uint32_t *list, int k, int which, struct any_list *spots)
{
    struct plan plan = {p, list, 0x1000, NULL, 0, 0, NULL, NULL}, *a = &plan;
    const uint64_t shown[ANY_EXTRAS] = {p->extra, p->extra2, p->extra3};
    int good = 1, any = 0;
    a->w = list_begin(p, a->w, &a->value);
    for (int i = 0; i < (which ? OWN : STEPS); i++) good &= step_any(a, list, &y.record[k][i], spots, i > 0); /* without an added frame only its small pictures, for the next */
    for (int part = 0; part < 3; part++) {
        any = 0;
        for (int i = 0; i < SHOWN; i++) if (SHOW[i].plan == which) {
            if (!shown[SHOW[i].picture]) return 0;
            good &= step_any(a, list, &y.record[k][OWN + i * 3 + part], spots, !any++);
        }
    }
    settle(a);
    return good && (any || !which) ? (uint32_t)(a->w - list) : 0;
}
