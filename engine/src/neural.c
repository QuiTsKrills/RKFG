/* MihawkGen for any game. Its network finds the motion in two finished pictures, made small; it needs nothing else of the game. The
 * passes are those of data/network.h up to the motion; fsr.c finishes it. Works on plain memory only, so it is tested on a PC.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "neural.h"
#include "moments.h"
#include "fsr.h"
#include "../data/fsr.h"
#include <string.h>
enum { FINAL = 15, PREPARE = 3, SMALL = 10, FIRST = 10, NET_MOST = 40, PASSES_N = sizeof PASSES / sizeof *PASSES, FLOW = 28, LAST = 29 };
/* The network runs once for all added pictures of a frame, for the middle: that is most of the work, and it does the middle best. The
 * last step moves its motion on to each moment. */
static const float ASKED = .5f;
static struct { uint32_t tables, small[2][SMALL / 2], net[2][NET_MOST]; int net_n; } y;
static uint32_t place(int i) { return OFF_IMAGES + IMAGES[i].offset - IMAGES[WEIGHTS_IMAGE].offset; }
uint64_t neural_weights(void) { return place(WEIGHTS_IMAGE); }
static uint32_t data_at(void) { return place(LAST) + IMAGES[LAST].size; }
enum { OWN_DATA = 0x20000 };
static struct motion found(void)
{
    const struct image *f = &IMAGES[FLOW];
    struct motion m = {NET_FLOW, data_at() + OWN_DATA, OFF_FSR_CODE, {{{0}}}, 0};
    for (int k = 0; k < 2; k++) { m.image[k][0].offset = place(FLOW); m.image[k][0].w = f->w; m.image[k][0].h = f->h; m.image[k][0].format = f->format & 0xffff; }
    return m;
}
uint64_t neural_end(const struct picture *p) { const struct motion m = found(); return finish_end(p, &m); }
uint32_t neural_finish(const struct picture *p, uint8_t *to, uint32_t *offset) { const struct motion m = found(); return finish_data(p, &m, to, offset); }
/* The small pictures come in two sets; the new one of a frame is the old one of the next. As drawn, 4, 6, 8, 10, 12 are the old. */
static int image_of(int ref, int state) { return ref >= 4 && ref < 4 + SMALL && !state ? ref ^ 1 : ref; }
static void bind(const struct picture *p, uint32_t *table, const struct pass *q, int binding, int ref, int state)
{
    const char kind = q->kind[binding];
    uint32_t *d = table + table_place(q->kind, q->count, binding) / 4;
    const struct image *m = &IMAGES[image_of(ref, state)];
    const uint64_t at = p->va + place(image_of(ref, state));
    if (kind == 'B') { d[0] = (uint32_t)at; d[1] = (uint32_t)(at >> 32) & 0xffff; d[2] = m->size; d[3] = 0x31016facu; return; }
    describe(d, at, m->w, m->h, m->format >> 16 ? m->format >> 16 : 1, m->format & 0xffff, m->tile);
    if (kind == 'S') sampler(d + 20, 1);
}
static void whole(const struct picture *p, uint32_t *table, const char *kinds, int n, int binding, uint64_t at)
{
    uint32_t *d = table + table_place(kinds, n, binding) / 4;
    describe(d, at, p->w, p->h, 1, p->hdr ? 50 : 56, 27);
    if (kinds[binding] == 'S') sampler(d + 20, 1);
}
static int is_net(const struct pass *q) { return q->program < FINAL; }
uint32_t neural_data(const struct picture *p, uint8_t *to, uint32_t *offset)
{
    uint64_t from_game[EXTRAS];
    const int sources_n = sources(p, from_game), pairs = sources_n * sources_n;
    uint32_t n = 0;
    *offset = data_at();
    y.tables = 0;
    y.net_n = 0;
    for (int i = FIRST; i < PASSES_N && is_net(&PASSES[i]); i++) y.net_n++;
    if (y.net_n > NET_MOST || 2 * (pairs + SMALL / 2 - 1 + (uint32_t)y.net_n) * TABLE > OWN_DATA) return 0;
    memset(to, 0, OWN_DATA);
    #define NEXT(where) (uint32_t *)(to + y.tables + n * TABLE); where = *offset + y.tables + n++ * TABLE
    for (int k = 0; k < 2; k++) {
        uint32_t none;
        for (int i = 0; i < SMALL / 2; i++) { /* the new picture made small, in five steps: every other pass */
            const struct pass *q = &PASSES[i * 2 + 1];
            for (int j = 0; j < (i ? 1 : pairs); j++) {
                uint32_t *t = NEXT(none);
                if (!j) y.small[k][i] = none;
                if (i) bind(p, t, q, 0, q->ref[0], k); else whole(p, t, q->kind, q->count, 0, from_game[j / sources_n]);
                bind(p, t, q, 1, q->ref[1], k);
            }
        }
        for (int i = 0; i < y.net_n; i++) {
            const struct pass *q = &PASSES[FIRST + i];
            uint32_t *t = NEXT(y.net[k][i]);
            for (int j = 0; j < q->count; j++) bind(p, t, q, j, q->ref[j], k);
        }
    }
    return y.tables + n * TABLE;
}
static uint32_t *wait(const struct picture *p, uint32_t *w, uint32_t *value)
{
    static const uint32_t FLUSH[2] = {0xc0004600u, 0x407u};
    memcpy(w, FLUSH, sizeof FLUSH);
    return list_finish(w + 2, p->va + OFF_MARK, (*value)++);
}
static void spot(const struct picture *p, const uint32_t *list, const uint32_t *w, uint32_t push, uint32_t table, struct any_list *spots)
{
    spots->at[spots->spots] = (uint16_t)(w - list) - 6 - push;
    spots->base[spots->spots] = (uint32_t)(p->va + table);
    spots->size[spots->spots++] = TABLE;
}
uint32_t make_neural(const struct picture *p, uint32_t *list, int k, int which, struct any_list *spots)
{
    uint32_t value = 0x1000, *w = list_begin(p, list, &value);
    if (!(w = finish_start(p, list, w, &value, k, which, 0, spots)) || !(w = finish_first(p, list, w, k, spots))) return 0;
    for (int i = 0; i < SMALL / 2; i++) {
        const struct pass *q = &PASSES[i * 2 + 1];
        w = list_run(w, p->va, &PROGRAMS[q->program], p->va + y.small[k][i], q->push, q->x, q->y);
        if (!i) spot(p, list, w, PROGRAMS[q->program].push, y.small[k][0], spots);
        w = wait(p, w, &value);
    }
    for (int i = 0; i < y.net_n && which; i++) {
        const struct pass *q = &PASSES[FIRST + i];
        uint32_t push[8];
        memcpy(push, q->push, sizeof push);
        if (q->program == PREPARE) memcpy(&push[3], &ASKED, 4);
        w = wait(p, list_run(w, p->va, &PROGRAMS[q->program], p->va + y.net[k][i], push, q->x, q->y), &value);
    }
    w = finish_rest(p, list, w, &value, k, which, spots);
    return w ? (uint32_t)(w - list) : 0;
}
