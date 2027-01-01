/* LSFG 4: the lists and tables for the graph in the user's own file (tools/lsfg). It sees the game's finished pictures only.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "lsfg.h"
#include "moments.h"
#include "fsr.h"
#include "../data/fsr.h"
#include <string.h>
struct image4 { uint32_t offset, w, h, format; };
struct program4 { uint32_t offset, rsrc1, rsrc2, x, y, z; char kind[24]; };
struct pass4 { uint16_t program, gx, gy, wait, bind[2]; };
struct bind4 { uint16_t image, mode; }; /* mode: 1 smooth, 2 black outside */
/* what the last step reads of the file's own: which of its bindings are the motions back and on */
enum { BACK = 5, ON = 6 };
enum { ADDED = 0xfffd, NEWER, OLDER, WORDS_MOST = LIST_BYTES / 4 - 256 };
static struct { const struct lsfg_head *h; const uint8_t *block, *code; const struct image4 *image; const struct program4 *program; const uint32_t *high; const struct pass4 *pass; const struct bind4 *bind; } f;

static uint32_t first_bind(const struct pass4 *p) { return p->bind[0] | (uint32_t)p->bind[1] << 16; }
static uint32_t table_size(const struct pass4 *p)
{
    const char *kind = f.program[p->program].kind;
    const int n = (int)strlen(kind);
    uint32_t most = 0;
    for (int i = 0; i < n; i++) { const uint32_t e = table_place(kind, n, i) + (kind[i] == 'S' ? 96 : kind[i] == 'I' ? 32 : 16); if (e > most) most = e; }
    return (most + 63) & ~63u;
}
static int uses_game(const struct pass4 *p)
{
    const char *kind = f.program[p->program].kind;
    for (int i = 0; kind[i]; i++) if (kind[i] == 'S' && f.bind[first_bind(p) + (uint32_t)i].image >= NEWER) return 1;
    return 0;
}
static int buffers(const struct picture *p) { uint64_t none[EXTRAS]; const int n = sources(p, none); return n ? n : 2; }
/* plain: which buffer came before is not known, so every pair has its table */
static int pairs(const struct picture *p) { return p->plain ? buffers(p) * buffers(p) : buffers(p); }
/* A real step may use an added picture as a scratch pad: it must be the one that is written next, never one that is shown */
static int uses_added(const struct pass4 *p)
{
    const char *kind = f.program[p->program].kind;
    for (int i = 0; kind[i]; i++) if ((kind[i] == 'S' || kind[i] == 'I') && f.bind[first_bind(p) + (uint32_t)i].image == ADDED) return 1;
    return 0;
}
/* tables of a pass: one for each pair of display buffers it may read, for each added picture it may write */
static uint32_t copies(const struct picture *p, const struct pass4 *q) { return (uint32_t)(uses_added(q) ? pairs(p) * ANY_EXTRAS : uses_game(q) ? pairs(p) : 1); }
static uint32_t tables_at(void) { return LSFG_BLOCKS; }
static const struct pass4 *passes(int list) { const struct pass4 *p = f.pass; for (int i = 0; i < list; i++) p += f.h->passes[i]; return p; }
/* where a pass has its table: both real lists, then the added frame's, each moment */
static uint32_t data_size(const struct picture *p)
{
    uint32_t at = tables_at();
    for (int l = 0; l < 2; l++) for (uint32_t i = 0; i < f.h->passes[l]; i++) at += table_size(passes(l) + i) * copies(p, passes(l) + i);
    return at;
}
static int check(struct lsfg_head *h, uint32_t size);
int lsfg_open(void *file, uint32_t size, uint32_t w, uint32_t h)
{
    uint8_t *at = file;
    memset(&f, 0, sizeof f);
    if (size > LSFG_MOST) return 0;
    while (size >= sizeof(struct lsfg_head)) {
        struct lsfg_head *part = (struct lsfg_head *)at;
        if (part->magic != LSFG_MAGIC || part->version != 2 || part->bytes < sizeof *part || part->bytes > size) return 0;
        if (!part->app && part->w == w && part->h == h) return check(part, part->bytes);
        at += part->bytes;
        size -= part->bytes;
    }
    return size ? 0 : -1;
}
static int check(struct lsfg_head *h, uint32_t size)
{
    void *file = h;
    if (size < sizeof *h || size > LSFG_MOST || size % 4 || h->magic != LSFG_MAGIC || h->version != 2 || h->bytes != size) return 0;
    uint32_t sum = 2166136261u;
    for (uint32_t i = 0; i < size / 4; i++) if (i != 3) sum = (sum ^ ((const uint32_t *)file)[i]) * 16777619u;
    if (sum != h->sum || h->images > 4096 || h->programs > 64 || h->high > 4096 || h->code > size || h->binds > 65536) return 0;
    uint64_t passes_n = 0, need = sizeof *h + 32;
    for (int i = 0; i < 4; i++) { if (h->passes[i] > 1024 || !h->passes[i]) return 0; passes_n += h->passes[i]; }
    f.block = (const uint8_t *)(h + 1);
    f.image = (const struct image4 *)(f.block + 32);
    f.program = (const struct program4 *)(f.image + h->images);
    f.high = (const uint32_t *)(f.program + h->programs);
    f.pass = (const struct pass4 *)(f.high + h->high);
    f.bind = (const struct bind4 *)(f.pass + passes_n);
    f.code = (const uint8_t *)(f.bind + h->binds);
    need += h->images * sizeof *f.image + h->programs * sizeof *f.program + h->high * 4ull + passes_n * sizeof *f.pass + h->binds * sizeof *f.bind + h->code;
    if (need != size || h->empty > h->memory || h->memory > IMAGES[COUNTERS].offset) return 0;
    for (uint32_t i = 0; i < h->images; i++) {
        const struct image4 *m = &f.image[i];
        const uint32_t each = m->format == 1 ? 1 : m->format == 13 ? 2 : m->format == 71 ? 8 : 4;
        if (!m->w || !m->h || m->w > 3840 || m->h > 2160 || m->offset & 0xff || m->offset + (uint64_t)((m->w * each + 255) & ~255u) * m->h > h->memory) return 0;
    }
    for (uint32_t i = 0; i < h->programs; i++) {
        const struct program4 *g = &f.program[i];
        if (g->offset & 0xff || g->offset >= h->code || g->rsrc2 & 1 || !memchr(g->kind, 0, sizeof g->kind) || !*g->kind) return 0;
    }
    for (uint32_t i = 0; i < h->high; i++) if (f.high[i] >= h->code / 4) return 0;
    for (uint64_t i = 0; i < passes_n; i++) {
        const struct pass4 *p = &f.pass[i];
        if (p->program >= h->programs) return 0;
        const char *kind = f.program[p->program].kind;
        const uint64_t b = first_bind(p), n = strlen(kind);
        if (b + n > h->binds) return 0;
        for (uint64_t j = 0; j < n; j++) if ((kind[j] == 'S' || kind[j] == 'I') && f.bind[b + j].image >= h->images && f.bind[b + j].image < ADDED) return 0;
    }
    f.h = h;
    for (int l = 2; l < 4; l++) { /* the one step of the added frame, with the motions where they are expected */
        const char *kind = f.program[passes(l)->program].kind;
        if (h->passes[l] != 1 || strlen(kind) <= ON || kind[BACK] != 'S' || kind[ON] != 'S' || f.bind[first_bind(passes(l)) + BACK].image >= h->images || f.bind[first_bind(passes(l)) + ON].image >= h->images) return 0;
    }
    if (data_size(&(struct picture){.n = PLAIN_MOST, .plain = 1}) <= LSFG_ROOM && h->code <= LSFG_CODE) return 1;
    f.h = 0;
    return 0;
}
uint32_t lsfg_empty(void) { return f.h ? f.h->empty : 0; }
static void fill(const struct picture *p, uint8_t *table, const struct pass4 *q, int k)
{
    const char *kind = f.program[q->program].kind;
    const struct bind4 *b = f.bind + first_bind(q);
    const int n = (int)strlen(kind), all = pairs(p);
    const uint64_t *const shown = p->extra;
    uint64_t from_game[EXTRAS] = {0};
    sources(p, from_game);
    for (int i = 0; i < n; i++) {
        uint32_t *d = (uint32_t *)(table + table_place(kind, n, i));
        const uint32_t image = b[i].image;
        if (kind[i] == 'U') {
            const uint64_t at = p->va + OFF_LSFG;
            d[0] = (uint32_t)at; d[1] = (uint32_t)(at >> 32) & 0xffff; d[2] = 32; d[3] = 0x31016facu;
        } else if (kind[i] == 'S' || kind[i] == 'I') {
            const int new = p->plain ? k % all / buffers(p) : k % all, old = p->plain ? k % all % buffers(p) : (k % all + buffers(p) - 1) % buffers(p);
            if (image >= ADDED) describe(d, image == OLDER ? from_game[old] : image == NEWER ? from_game[new] : shown[k / all], f.h->w, f.h->h, 1, p->hdr ? 50 : 56, 27);
            else describe(d, p->va + OFF_IMAGES + f.image[image].offset, f.image[image].w, f.image[image].h, 1, f.image[image].format, 0);
            if (kind[i] == 'S') { sampler(d + 20, b[i].mode & 1); if (b[i].mode & 2) d[20] = 6u | 6u << 3 | 6u << 6; } /* transparent black outside */
        }
    }
}
uint32_t make_lsfg_code(const struct picture *p, uint8_t *to)
{
    memcpy(to, f.code, f.h->code);
    memset(to + f.h->code, 0, -f.h->code & 7);
    place_code((uint32_t *)to, f.high, f.h->high, p->va);
    return (f.h->code + 7) & ~7u;
}
static struct motion found(void)
{
    struct motion m = {TWO_FLOWS, (OFF_IMAGES + f.h->memory + 0xffff) & ~0xffffu, OFF_LSFG_LAST, {{{0}}}, ((const float *)f.block)[4]};
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 2; i++) {
            const struct image4 *a = &f.image[f.bind[first_bind(passes(2 + k)) + (i ? ON : BACK)].image];
            m.image[k][i].offset = OFF_IMAGES + a->offset; m.image[k][i].w = a->w; m.image[k][i].h = a->h; m.image[k][i].format = a->format;
        }
    return m;
}
uint64_t lsfg_end(const struct picture *p) { const struct motion m = found(); return finish_end(p, &m); }
uint32_t lsfg_finish(const struct picture *p, uint8_t *to, uint32_t *offset) { const struct motion m = found(); return finish_data(p, &m, to, offset); }
uint32_t make_lsfg_data(const struct picture *p, uint8_t *to)
{
    const uint32_t size = data_size(p);
    memset(to, 0, size);
    memcpy(to, f.block, 32);
    uint32_t at = tables_at();
    for (int l = 0; l < 2; l++)
        for (uint32_t i = 0; i < f.h->passes[l]; i++) {
            const struct pass4 *q = passes(l) + i;
            for (int k = 0; k < (int)copies(p, q); k++, at += table_size(q)) fill(p, to + at, q, k);
        }
    return size;
}
static uint32_t *settle(uint32_t *w, uint64_t mark, uint32_t *value)
{
    static const uint32_t DONE[2] = {0xc0004600u, 0x407u};
    memcpy(w, DONE, sizeof DONE);
    return list_finish(w + 2, mark, (*value)++);
}
static uint32_t make(const struct picture *p, uint32_t *list, int state, int k, int plan, struct any_list *spots)
{
    uint32_t value = 0x1000, *w = list_begin(p, list, &value), at = tables_at(), last = ~0u;
    if (!(w = finish_start(p, list, w, &value, state, plan, 1, spots)) || !(w = finish_first(p, list, w, state, spots))) return 0;
    const uint64_t mark = p->va + OFF_MARK, tables = p->va + OFF_LSFG;
    for (int l = 0; l < 2; l++)
        for (uint32_t i = 0; i < f.h->passes[l]; i++) {
            const struct pass4 *q = passes(l) + i;
            const struct program4 *g = &f.program[q->program];
            const uint32_t size = table_size(q), each = copies(p, q), mine = each > 1 ? (uint32_t)k : 0, table = at + mine * size, first = at;
            at += size * each;
            if (l != state) continue;
            if (w - list > WORDS_MOST) return 0;
            if (q->wait) w = settle(w, mark, &value);
            w = list_step(w, p->va, &(struct program){OFF_LSFG_CODE + g->offset, g->rsrc1, g->rsrc2, g->x, g->y, g->z, 0}, tables + table, q->gx, q->gy, q->program == last);
            if (each > 1) { /* the table's address is six words from the end of a step */
                if (spots->spots == ANY_SPOTS) return 0;
                spots->at[spots->spots] = (uint16_t)(w - list) - 6;
                spots->base[spots->spots] = (uint32_t)(tables + first);
                spots->nth[spots->spots] = uses_added(q) ? 1 : 0;
                spots->size[spots->spots++] = size;
            }
            last = q->program;
        }
    w = settle(w, mark, &value);
    w = finish_rest(p, list, w, &value, state, plan, spots);
    return w ? (uint32_t)(w - list) : 0;
}
uint32_t make_lsfg_any(const struct picture *p, uint32_t *list, int state, int plan, struct any_list *spots) { return make(p, list, state, 0, plan, spots); }
uint32_t lsfg_memory(void) { return f.h ? f.h->memory : 0; }
