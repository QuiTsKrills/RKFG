/* LSFG 4: the lists and tables for the graph in the user's own file (tools/lsfg). It sees the game's finished pictures only.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "lsfg.h"
#include "any.h"
#include <string.h>
struct image4 { uint32_t offset, w, h, format; };
struct program4 { uint32_t offset, rsrc1, rsrc2, x, y, z; char kind[24]; };
struct pass4 { uint16_t program, gx, gy, wait, bind[2]; };
struct bind4 { uint16_t image, mode; }; /* mode: 1 smooth, 2 black outside */
enum { ADDED = 0xfffd, NEWER, OLDER, WORDS_MOST = LIST_BYTES / 4 - 256, WAYS = 3 }; /* an added frame at 1/2, 1/3, 2/3 */
static const float TIMES[WAYS] = {.5f, 1.0f / 3, 2.0f / 3};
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
static int buffers(const struct picture *p) { return p->n ? p->n : 2; }
/* plain: which buffer came before is not known, so every pair has its table */
static int pairs(const struct picture *p) { return p->plain ? buffers(p) * buffers(p) : buffers(p); }
/* tables of a pass: one for each display buffer it may read, times three for the added frame */
static uint32_t copies(const struct picture *p, int list, const struct pass4 *q) { return (uint32_t)((uses_game(q) ? pairs(p) : 1) * (list < 2 ? 1 : WAYS)); }
static uint32_t tables_at(void) { return ((f.h->code + 0xff) & ~0xffu) + LSFG_BLOCKS; }
static const struct pass4 *passes(int list) { const struct pass4 *p = f.pass; for (int i = 0; i < list; i++) p += f.h->passes[i]; return p; }
/* where a pass has its table: both real lists, then the added frame's, three ways each */
static uint32_t data_size(const struct picture *p)
{
    uint32_t at = tables_at();
    for (int l = 0; l < 4; l++) for (uint32_t i = 0; i < f.h->passes[l]; i++) at += table_size(passes(l) + i) * copies(p, l, passes(l) + i);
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
    if (data_size(&(struct picture){.n = PLAIN_MOST, .plain = 1}) <= LSFG_ROOM) return 1;
    f.h = 0;
    return 0;
}
uint32_t lsfg_empty(void) { return f.h ? f.h->empty : 0; }
static void fill(const struct picture *p, uint8_t *table, const struct pass4 *q, int k, int way)
{
    const char *kind = f.program[q->program].kind;
    const struct bind4 *b = f.bind + first_bind(q);
    const int n = (int)strlen(kind);
    for (int i = 0; i < n; i++) {
        uint32_t *d = (uint32_t *)(table + table_place(kind, n, i));
        const uint32_t image = b[i].image;
        if (kind[i] == 'U') {
            const uint64_t at = p->va + OFF_LSFG + tables_at() - LSFG_BLOCKS + (uint32_t)way * 64;
            d[0] = (uint32_t)at; d[1] = (uint32_t)(at >> 32) & 0xffff; d[2] = 32; d[3] = 0x31016facu;
        } else if (kind[i] == 'S' || kind[i] == 'I') {
            if (image >= ADDED) describe(d, image == OLDER ? p->game[p->plain ? k % buffers(p) : (k + buffers(p) - 1) % buffers(p)] : image == NEWER ? p->game[p->plain ? k / buffers(p) : k] : way == 3 ? p->extra2 : p->extra, f.h->w, f.h->h, 1, p->hdr ? 50 : 56, 27);
            else describe(d, p->va + OFF_IMAGES + f.image[image].offset, f.image[image].w, f.image[image].h, 1, f.image[image].format, 0);
            if (kind[i] == 'S') { sampler(d + 20, b[i].mode & 1); if (b[i].mode & 2) d[20] = 6u | 6u << 3 | 6u << 6; } /* transparent black outside */
        }
    }
}
uint32_t make_lsfg_data(const struct picture *p, uint8_t *to)
{
    const uint32_t size = data_size(p);
    memset(to, 0, size);
    memcpy(to, f.code, f.h->code);
    place_code((uint32_t *)to, f.high, f.h->high, p->va);
    uint8_t *block = to + tables_at() - LSFG_BLOCKS;
    for (int w = 0; w <= WAYS; w++) {
        memcpy(block + w * 64, f.block, 32);
        if (w) memcpy(block + w * 64 + 20, &TIMES[w - 1], 4);
    }
    uint32_t at = tables_at();
    for (int l = 0; l < 4; l++)
        for (uint32_t i = 0; i < f.h->passes[l]; i++) {
            const struct pass4 *q = passes(l) + i;
            for (int w = l < 2 ? 0 : 1; w <= (l < 2 ? 0 : WAYS); w++)
                for (int k = 0; k < (uses_game(q) ? pairs(p) : 1); k++, at += table_size(q)) fill(p, to + at, q, k, w);
        }
    return size;
}
static uint32_t *settle(uint32_t *w, uint64_t mark, uint32_t *value)
{
    static const uint32_t DONE[2] = {0xc0004600u, 0x407u};
    memcpy(w, DONE, sizeof DONE);
    return list_finish(w + 2, mark, (*value)++);
}
static uint32_t make(const struct picture *p, uint32_t *list, int state, int k, int added, struct any_list *spots)
{
    uint32_t value = 0x1000, *w = list_begin(p, list, &value), at = tables_at(), last = ~0u;
    const uint64_t mark = p->va + OFF_MARK, tables = p->va + OFF_LSFG;
    if (!p->plain) w = list_depth(p, w, k, &value);
    for (int l = 0; l < 4; l++)
        for (uint32_t i = 0; i < f.h->passes[l]; i++) {
            const struct pass4 *q = passes(l) + i;
            const struct program4 *g = &f.program[q->program];
            const uint32_t size = table_size(q);
            const uint32_t each = uses_game(q) ? (uint32_t)pairs(p) : 1, mine = each > 1 ? (uint32_t)k : 0;
            for (int way = l < 2 ? 0 : 1; way <= (l < 2 ? 0 : WAYS); way++, at += size * each) {
                if ((l & 1) != state || (way && (added == 2) != (way > 1))) continue;
                if (w - list > WORDS_MOST) return 0;
                if (q->wait || (l > 1 && i == 0 && way < 3)) w = settle(w, mark, &value);
                w = list_step(w, p->va, &(struct program){OFF_LSFG + g->offset, g->rsrc1, g->rsrc2, g->x, g->y, g->z, 0}, tables + at + mine * size, q->gx, q->gy, q->program == last);
                if (spots && each > 1) { /* the table's address is six words from the end of a step */
                    if (spots->spots == ANY_SPOTS) return 0;
                    spots->at[spots->spots] = (uint32_t)(w - list) - 6;
                    spots->base[spots->spots] = (uint32_t)(tables + at);
                    spots->size[spots->spots++] = size;
                }
                last = q->program;
            }
        }
    w = settle(w, mark, &value);
    return (uint32_t)(w - list);
}
uint32_t make_lsfg(const struct picture *p, uint32_t *list, int state, int k, int added) { return make(p, list, state, k, added, 0); }
uint32_t make_lsfg_any(const struct picture *p, uint32_t *list, int state, int added, struct any_list *spots) { return make(p, list, state, 0, added, spots); }
uint32_t lsfg_memory(void) { return f.h ? f.h->memory : 0; }
