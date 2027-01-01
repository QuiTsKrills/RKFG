/* The code that runs in a game RKFG knows nothing of, in place of a few system functions the game imports. It notes the game's
 * display buffers, registers one more like them and puts the added frame before the game's.
 * No data, no calls but through the shared page. SPDX-License-Identifier: GPL-3.0-or-later */
#include "any.h"
#define S ((struct any *)ANY_MARK)
#define PART static __attribute__((noinline))
#define ENTRY(n) __attribute__((section(".text." n), used))
#define FENCE() __asm__ volatile("" : : : "memory")
struct list { uint32_t *bottom, *top, *up, *down; uint64_t grow, context; };
struct buffer { uint64_t at, meta, a, b; };
struct submit { const uint32_t *words; uint32_t n, zero; };

static inline uint64_t ticks(void) { uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return (uint64_t)hi << 32 | lo; }
static inline int whole(const struct list *l) { return l->up && l->down && l->up >= l->bottom && l->up <= l->down; }
PART int64_t memory(struct any *s, int64_t from, int64_t to, uint64_t size, int type, uint64_t *va)
{
    int64_t phys = 0;
    void *at = 0;
    s->rc_alloc = ((int (*)(int64_t, int64_t, uint64_t, uint64_t, int, int64_t *))s->fn_alloc)(from, to, size, 0x200000, type, &phys);
    if (s->rc_alloc < 0) return -1;
    s->rc_map = ((int (*)(void **, uint64_t, int, int, int64_t, uint64_t))s->fn_map)(&at, size, 0x33, 0, phys, 0x200000);
    if (s->rc_map < 0) { ((int (*)(int64_t, uint64_t))s->fn_release)(phys, size); return -1; }
    *va = (uint64_t)at;
    return phys;
}
PART void release_pictures(struct any *s, int from)
{
    while (s->pictures > from) {
        const int i = --s->pictures;
        ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->picture_at[i], s->picture_bytes);
        ((int (*)(int64_t, uint64_t))s->fn_release)(s->picture_phys[i], s->picture_bytes);
    }
}
PART void release(struct any *s)
{
    if (s->va) ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->va, ANY_BLOCK);
    if (s->va && !s->flexible) ((int (*)(int64_t, uint64_t))s->fn_release)(s->phys, ANY_BLOCK);
    release_pictures(s, 0);
    s->va = 0;
}
PART uint64_t largest(struct any *s, int64_t *from)
{
    uint64_t size = 0;
    int64_t at = 0;
    if (!s->fn_available || ((int (*)(int64_t, int64_t, uint64_t, int64_t *, uint64_t *))s->fn_available)(0, (int64_t)((uint64_t (*)(void))s->fn_memsize)(), 0x200000, &at, &size) < 0) return 0;
    *from = at;
    return size;
}
/* At the end of the largest free piece, one below the other: what is left for the game stays in one piece, and so does what is given
 * back to it. Else wherever there is room. */
PART int64_t find(struct any *s, uint64_t size, uint64_t *va)
{
    int64_t from = 0, phys = -1;
    const uint64_t room = largest(s, &from);
    if (room >= size) {
        const int64_t end = (from + (int64_t)room) & ~0x1fffffll;
        if (end - (int64_t)size >= from) phys = memory(s, end - (int64_t)size, end, size, 12, va);
    }
    return phys >= 0 ? phys : memory(s, 0, (int64_t)((uint64_t (*)(void))s->fn_memsize)(), size, 12, va);
}
/* Up to as many pictures as are wished, while so much is left besides */
PART void more_pictures(struct any *s, uint64_t besides)
{
    int64_t from = 0;
    while (s->pictures < s->pictures_wanted && s->pictures < ANY_EXTRAS) {
        uint64_t at = 0;
        if (besides && largest(s, &from) < s->picture_bytes + besides) break;
        const int64_t more = find(s, s->picture_bytes, &at);
        if (more < 0) break;
        s->picture_phys[s->pictures] = more; s->picture_at[s->pictures] = at;
        s->pictures++;
    }
}
/* picture: how large the added one has to be; the full size while that is not known */
PART void take(struct any *s, uint64_t picture)
{
    if (s->magic != ANY_MAGIC || s->stage != ANY_NEW || s->tries > 60) return;
    if (s->look) {
        int64_t from = 0;
        if (!s->all) s->all = largest(s, &from);
        return;
    }
    s->stage = ANY_TOOK;
    s->tries++;
    uint64_t at = 0;
    int64_t where = 0;
    s->largest = largest(s, &where);
    if (!s->room_bytes) { s->room_at = (uint64_t)where; s->room_bytes = s->largest; }
    const int64_t first = find(s, picture, &at);
    if (first < 0) { s->stage = ANY_NEW; return; }
    s->picture_phys[0] = first; s->picture_at[0] = at; s->picture_bytes = picture; s->pictures = 1;
    /* more pictures only for more than one added frame, and only what is left over */
    if (!s->given) more_pictures(s, 0);
    uint64_t va = 0;
    int64_t phys = find(s, ANY_BLOCK, &va);
    s->flexible = 0;
    if (phys < 0 && s->fn_flexible) { /* the pool for ordinary data: good enough for this block, the screen cannot show from it */
        void *flexible = 0;
        s->rc_flexible = ((int (*)(void **, uint64_t, int, int))s->fn_flexible)(&flexible, ANY_BLOCK, 0x33, 0);
        if (s->rc_flexible >= 0 && flexible) { va = (uint64_t)flexible; s->flexible = 1; }
        else if (s->pictures > 1) { release_pictures(s, s->pictures - 1); phys = find(s, ANY_BLOCK, &va); }
    }
    const int64_t staging = va ? (int64_t)((void *(*)(void *, uint64_t, int, int, int, int64_t))s->fn_mmap)(0, ANY_PIECE, 3, 0x1002, -1, 0) : -1;
    s->phys = phys; s->va = va;
    s->stage = ANY_READY;
    if (!staging || staging == -1) { release(s); s->stage = ANY_NEW; return; }
    s->staging = (uint64_t)staging;
}
/* The game asks how much memory there is, to divide it up: what is ours is not there. */
ENTRY("entry") uint64_t any_memsize(void)
{
    struct any *s = S;
    s->first_calls++;
    if (!s->given) take(s, ANY_PICTURE);
    const uint64_t all = ((uint64_t (*)(void))s->fn_memsize)(), ours = s->stage == ANY_READY ? s->picture_bytes * (uint32_t)s->pictures + (s->flexible ? 0 : ANY_BLOCK) : 0;
    return all > ours * 4 ? all - ours : all;
}
PART void output_120(struct any *s, int handle);
/* The work block goes to the pool for ordinary data, if that has plenty, and leaves its place to the game */
PART int move_block(struct any *s)
{
    uint64_t left = 0;
    void *to = 0;
    if (s->flexible || !s->fn_flexible || !s->fn_flexible_left || ((int (*)(uint64_t *))s->fn_flexible_left)(&left) || left < 5ull * ANY_BLOCK) return 0;
    s->rc_flexible = ((int (*)(void **, uint64_t, int, int))s->fn_flexible)(&to, ANY_BLOCK, 0x33, 0);
    if (s->rc_flexible < 0 || !to) return 0;
    ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->va, ANY_BLOCK);
    ((int (*)(int64_t, uint64_t))s->fn_release)(s->phys, ANY_BLOCK);
    s->va = (uint64_t)to;
    s->flexible = 1;
    return 1;
}
/* The game takes memory. Ours is taken first; if that leaves too little for the game, it is given back and the game goes on without us. */
PART int give_back(struct any *s, uint64_t size)
{
    if (s->stage != ANY_READY || s->lists_for != ~0u) return 0;
    for (uint32_t i = 0; i < s->sets_n; i++) if (s->sets[i].extra >= 0) return 0;
    s->given++;
    s->asked = size;
    if (move_block(s)) return 1;
    if (s->pictures > 1) {
        const int64_t hole = s->picture_phys[s->pictures - 1];
        uint64_t va = 0;
        release_pictures(s, s->pictures - 1);
        /* the block moves up into its place, so that what the game gets is in one piece with the rest */
        const int64_t up = s->flexible || (int64_t)s->phys > hole || s->picture_bytes < ANY_BLOCK ? -1 : memory(s, hole + (int64_t)(s->picture_bytes - ANY_BLOCK), hole + (int64_t)s->picture_bytes, ANY_BLOCK, 12, &va);
        if (up >= 0) {
            ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->va, ANY_BLOCK);
            ((int (*)(int64_t, uint64_t))s->fn_release)(s->phys, ANY_BLOCK);
            s->phys = up; s->va = va;
        }
        return 1;
    }
    s->stage = ANY_GIVEN;
    release(s);
    s->stage = ANY_NEW; /* once more when the game has all it wants */
    return 1;
}
ENTRY("allocate") int any_allocate(int64_t from, int64_t to, uint64_t size, uint64_t align, int type, int64_t *phys)
{
    struct any *s = S;
    int (*const f)(int64_t, int64_t, uint64_t, uint64_t, int, int64_t *) = (int (*)(int64_t, int64_t, uint64_t, uint64_t, int, int64_t *))s->fn_allocate;
    if (!s->given) take(s, ANY_PICTURE);
    s->memory_calls++;
    int rc = f(from, to, size, align, type, phys);
    while (rc < 0 && give_back(s, size)) rc = f(from, to, size, align, type, phys);
    if (rc >= 0) s->game_bytes += size;
    return rc;
}
ENTRY("main") int any_allocate_main(uint64_t size, uint64_t align, int type, int64_t *phys)
{
    struct any *s = S;
    int (*const f)(uint64_t, uint64_t, int, int64_t *) = (int (*)(uint64_t, uint64_t, int, int64_t *))s->fn_allocate_main;
    if (!s->given) take(s, ANY_PICTURE);
    s->memory_calls++;
    int rc = f(size, align, type, phys);
    while (rc < 0 && give_back(s, size)) rc = f(size, align, type, phys);
    if (rc >= 0) s->game_bytes += size;
    return rc;
}
ENTRY("available") int any_available(int64_t from, int64_t to, uint64_t align, int64_t *phys, uint64_t *size)
{
    struct any *s = S;
    if (!s->given) take(s, ANY_PICTURE);
    return ((int (*)(int64_t, int64_t, uint64_t, int64_t *, uint64_t *))s->fn_available)(from, to, align, phys, size);
}
/* The game hands over its display buffers: one more of the same kind goes with them. If the system will not have it, the game's alone. */
ENTRY("register") int any_register(int handle, int set, int start, const struct buffer *b, int n, const uint64_t *attribute, int category, void *option)
{
    struct any *s = S;
    int (*const f)(int, int, int, const struct buffer *, int, const uint64_t *, int, void *) = (int (*)(int, int, int, const struct buffer *, int, const uint64_t *, int, void *))s->fn_register;
    if (s->magic != ANY_MAGIC || !b || !attribute || n < 2 || n > 8) return f(handle, set, start, b, n, attribute, category, option);
    if (s->force) output_120(s, handle); /* the system takes it best right before the buffers */
    const uint32_t w = ((const uint32_t *)attribute)[3], h = ((const uint32_t *)attribute)[4];
    const uint32_t format = (uint32_t)(attribute[4] >> 56);
    int rc = -1, extra = -1, extras = 0, compressed = 0;
    for (int k = 0; k < n; k++) compressed |= b[k].meta != 0;
    const uint64_t bytes = w && h && w <= 3840 && h <= 2160 ? any_picture(w, h) : 0;
    if (bytes) take(s, bytes);
    /* the game has its memory by now: what it left may do for the pictures that were given back */
    if (s->stage == ANY_READY && s->given && s->lists_for == ~0u) more_pictures(s, 0x4000000);
    if (s->stage == ANY_READY && bytes && bytes <= s->picture_bytes && !compressed && (format == 0x80 || format == 0x81) && start >= 0 && start + n < 16) {
        volatile uint64_t all[(8 + ANY_EXTRAS) * 4];
        for (int k = 0; k < n * 4; k++) all[k] = ((const uint64_t *)b)[k];
        /* smaller pictures share a block */
        int m = 0;
        for (int k = 0; k < s->pictures; k++)
            for (uint64_t at = 0; at + bytes <= s->picture_bytes && m < ANY_EXTRAS && m < s->pictures_wanted && start + n + m < 16; at += bytes) s->extra_at[m++] = s->picture_at[k] + at;
        for (int k = 0; k < m; k++) { all[(n + k) * 4] = s->extra_at[k]; all[(n + k) * 4 + 1] = all[(n + k) * 4 + 2] = all[(n + k) * 4 + 3] = 0; }
        for (; m && rc < 0; m--) {
            s->rc_extra = rc = f(handle, set, start, (const struct buffer *)(uint64_t)all, n + m, attribute, category, option);
            if (rc >= 0) { extra = start + n; extras = m; }
        }
    }
    if (rc < 0) rc = f(handle, set, start, b, n, attribute, category, option);
    if (rc < 0) return rc;
    uint32_t i = 0;
    while (i < s->sets_n && (s->sets[i].handle != handle || s->sets[i].set != set)) i++;
    if (i == ANY_SETS) return rc;
    volatile struct any_set *to = &s->sets[i];
    to->handle = handle; to->set = set; to->start = start; to->count = n; to->category = category; to->extra = extra; to->extras = extras; to->compressed = (uint32_t)compressed; to->w = w; to->h = h;
    for (int k = 0; k < n; k++) to->at[k] = b[k].at;
    for (int k = 0; k < 10; k++) to->attribute[k] = attribute[k];
    FENCE();
    if (i == s->sets_n) s->sets_n++;
    s->now = -1; /* seen again at the next flip */
    s->last_large = -1;
    s->display++;
    return rc;
}
PART void copy_piece(struct any *s)
{
    if (s->copy_length <= ANY_PIECE && s->copy_offset + s->copy_length <= ANY_WORK) {
        const volatile uint64_t *from = (const volatile uint64_t *)s->staging;
        volatile uint64_t *to = (volatile uint64_t *)(s->va + s->copy_offset);
        for (uint64_t i = 0; i < s->copy_length / 8; i++) to[i] = from[i];
    }
    FENCE();
    s->copy_done = s->copy_seq;
}
/* Common to every flip. 1: this frame may get an added one */
PART int arrive(struct any *s, int handle, int index)
{
    s->calls++;
    if (s->look && s->calls == 250) { int64_t from = 0; s->largest = largest(s, &from); } /* what the running game leaves */
    if (s->pending_from) { s->pending_from = 0; s->no_room++; s->gap = 1; s->last = -1; } /* the game sent that buffer some other way */
    if (s->stage != ANY_READY) return 0;
    if (s->copy_seq != s->copy_done) copy_piece(s);
    if (s->lists_for == s->display) {
        const volatile uint64_t *const clock = (const volatile uint64_t *)(s->va + s->off_clock);
        const uint64_t from = clock[0], to = clock[1];
        if (to > from && to - from < 10000000 && to != s->gpu_last) { s->gpu_sum += to - from; s->gpu_n++; s->gpu_last = to; }
    }
    if (!(s->calls & 15) && s->lists_for == s->display) {
        volatile uint8_t *const used = (volatile uint8_t *)(s->va + s->off_used);
        for (uint32_t i = 0; i < 17 * 256; i++) {
            if ((i & 255) > 29 || !used[i]) continue;
            s->used_x |= 1u << (i & 255);
            s->used_y |= 1u << (i >> 8);
            used[i] = 0;
        }
    }
    if (!(s->calls & 7) && s->fn_status) {
        volatile uint8_t t[512];
        for (uint32_t i = 0; i < sizeof t; i++) t[i] = 0;
        if (!((int (*)(volatile uint8_t *))s->fn_status)(t)) s->system = (t[4] ? 1u : 0u) | (t[5] ? 2u : 0u);
        s->looks++;
    }
    int i = -1;
    for (uint32_t k = 0; k < s->sets_n; k++) if (s->sets[k].handle == handle && index >= s->sets[k].start && index < s->sets[k].start + s->sets[k].count) i = (int)k;
    if (i < 0) { s->other_handle++; return 0; }
    if (i != s->now) { s->now = i; s->last = -1; s->free = s->sets[i].extras > 0 ? s->free % (uint32_t)s->sets[i].extras : 0; s->display++; s->gap = 1; s->last_large = -1; }
    return (s->on || s->large || s->as_small) && !s->rest && !(s->system & 2) && s->lists_for == s->display && s->sets[i].extra >= 0;
}
/* Holds the game while too many frames wait for the screen, and never lets it run ahead of its own pace. */
PART void output_120(struct any *s, int handle)
{
    s->offered = ((int (*)(int, unsigned, void *, void *, void *))s->fn_offers)(handle, 15, 0, 0, 0);
    s->rc_output = s->offered > 0 ? ((int (*)(int, unsigned, void *, void *, void *))s->fn_output)(handle, 15, 0, 0, 0) : -1;
}
PART void pace(struct any *s, int handle)
{
    uint64_t st[16], vb[8];
    for (int i = 0; i < 16; i++) ((volatile uint64_t *)st)[i] = 0;
    for (int i = 0; i < 8; i++) ((volatile uint64_t *)vb)[i] = 0;
    if (s->fn_vblank && !((int (*)(int, uint64_t *))s->fn_vblank)(handle, vb)) s->vblanks = (uint32_t)vb[0];
    if (s->ask == 1) { output_120(s, handle); s->ask = 2; }
    /* At a forced 120 Hz the game alone keeps the pace it has at 60. */
    const int rate = !s->on || s->rest || s->system & 2 ? s->force && s->high && !s->rate ? 1 : s->rate : 0;
    if (rate + 1 != s->rate_set || !(s->calls % 300)) { if (s->rate_set || s->on || s->force) ((int (*)(int, int))s->fn_rate)(handle, rate); s->rate_set = rate + 1; }
    const int adding = s->on && !s->rest && !(s->system & 2);
    if ((!adding && !(s->force && s->high)) || ((int (*)(int, uint64_t *))s->fn_pending)(handle, st)) return;
    uint32_t waited = 0;
    uint64_t now = ticks();
    /* a frame may follow the one before after as many refreshes as that one lasts, to the refresh: else the pace would wander */
    const uint32_t least = !s->fn_vblank ? 0 : adding ? (uint32_t)s->turn_length : s->least;
    while (((adding && (int32_t)(st[6] >> 32) > s->queue) || (least ? s->vblanks - s->released_at < least : now - s->released < s->min_ticks)) && waited < 40000) {
        ((int (*)(unsigned))s->fn_sleep)(500);
        waited += 500;
        for (int i = 0; i < 16; i++) ((volatile uint64_t *)st)[i] = 0;
        ((int (*)(int, uint64_t *))s->fn_pending)(handle, st);
        if (s->fn_vblank && !((int (*)(int, uint64_t *))s->fn_vblank)(handle, vb)) s->vblanks = (uint32_t)vb[0];
        now = ticks();
    }
    if (s->released && now - s->released > s->min_ticks + s->min_ticks / 2) s->late++;
    s->released = now;
    s->released_at = s->vblanks;
    if (waited >= 4000) s->waits++; /* not what only brings it in step */
}
/* How long this frame stays and how many pictures it gets, itself included. Lengths differ by one, so that the game keeps its own pace. */
PART int choose(struct any *s, const struct any_set *set, int may)
{
    s->spare += s->length;
    int length = (int)(s->spare >> 16);
    if (length > 4) length = 4;
    if (length < 1) length = 1;
    s->spare = s->spare < (uint32_t)length << 16 ? 0 : (s->spare - ((uint32_t)length << 16)) & 0xffff;
    s->turn_length = length;
    if (!may) return 0;
    int n = s->each > length ? length : s->each;
    while (n > 1 && (n - 1 > set->extras || !s->list[any_plan(length, n)][s->turn & 1].words)) n--;
    return n < 1 ? 1 : n;
}
/* The frame's list at w; its end, or 0. The frame before must be the one the list expects, else this one only prepares the next. */
PART uint32_t *put(struct any *s, uint32_t *w, int handle, int index, int *pictures, int *shown)
{
    const struct any_set *set = &s->sets[s->now];
    const int cur = index - set->start, last = s->last;
    if (s->gap) s->last_large = -1;
    if (cur < 0 || cur >= set->count) { s->bad_list++; return 0; }
    const int n = choose(s, set, s->on && !s->gap && last >= 0 && last != cur && (!s->large || s->last_large >= 0));
    const int plan = any_plan(s->turn_length, n);
    const struct any_list *l = &s->list[plan][s->turn & 1];
    if (!l->words) { s->bad_list++; return 0; }
    *pictures = n;
    /* every list may write to the first one (LSFG) */
    const int all = l->copied ? l->slot + 1 : l->added;
    for (int i = 0; i < (all ? all : 1); i++) {
        uint32_t *const from_w = w;
        const uint32_t rc = ((uint32_t (*)(uint32_t **, uint32_t, uint32_t, uint32_t, int))s->fn_wait)(&w, 32, 0, (uint32_t)handle, set->extra + ((int)s->free + i) % set->extras);
        if (rc || w != from_w + 32) { s->no_wait++; return 0; }
    }
    const volatile uint32_t *from = (const volatile uint32_t *)(s->va + s->off_lists + ((uint32_t)plan * 2 + (s->turn & 1)) * (uint64_t)ANY_RING);
    for (uint32_t i = 0; i < l->words; i++) w[i] = from[i];
    /* the pair of pictures they are made from: the game's buffers, or the large ones of ours */
    const uint32_t extras = (uint32_t)set->extras, count = (uint32_t)set->count, of = s->large ? extras : count, slot = (s->free + l->slot) % extras;
    const uint32_t new = s->large ? slot : (uint32_t)cur, old = s->large ? s->last_large < 0 ? slot : (uint32_t)s->last_large : last < 0 ? (uint32_t)cur : (uint32_t)last;
    for (uint32_t i = 0; i < l->spots; i++) {
        const uint32_t nth = l->nth[i];
        w[l->at[i]] = l->base[i] + l->size[i] * (nth == NTH_USED ? (uint32_t)cur : nth == NTH_LARGE ? slot * count + (uint32_t)cur : new * of + old + (nth ? (s->free + nth - 1) % extras * of * of : 0));
    }
    if (s->large) s->last_large = (int32_t)slot;
    s->turn++;
    s->gap = 0;
    s->used = all;
    /* The game's picture is shown from the copy, so that the game may draw into its own again without waiting for the screen */
    if (l->copied) *shown = set->extra + (int)slot;
    return w + l->words;
}
/* The flips before the game's own: from the first new picture on, one for each refresh. The picture before stays without a flip of its
 * own until then: one would only come after this frame is done, and a game with two buffers waits until its last one has left the screen. */
PART void flips(struct any *s, struct list *l, int handle, int n, int64_t arg)
{
    void *(*const flip)(void *, int, int, unsigned, int64_t) = (void *(*)(void *, int, int, unsigned, int64_t))s->fn_dcb_flip;
    const struct any_set *set = &s->sets[s->now];
    if (n < 1) n = 1;
    int shown = set->start + s->last, made = 0;
    const int length = s->turn_length;
    for (int j = 1; j < length; j++) {
        /* the k-th of n new pictures comes at the refresh nearest to k / n */
        if (made + 1 < n && (2 * (made + 1) * length + n) / (2 * n) <= j) shown = set->extra + ((int)s->free + made++) % set->extras;
        if (made) flip(l, handle, shown, 1, arg);
    }
    s->added += (uint32_t)made;
    s->free = (s->free + (uint32_t)s->used) % (uint32_t)set->extras;
}
/* An own command buffer: free again after ANY_RINGS more, by when the screen has shown it */
PART uint32_t *own(struct any *s) { return (uint32_t *)(s->va + ANY_WORK + (s->ring_next++ % ANY_RINGS) * (uint64_t)ANY_RING); }
PART int send_own(struct any *s, uint32_t *from, uint32_t *to)
{
    for (uint64_t a = (uint64_t)from & ~63ull; a < (uint64_t)to; a += 64) __asm__ volatile("clflush (%0)" : : "r"(a));
    __asm__ volatile("mfence" : : : "memory");
    struct submit d;
    *(const uint32_t *volatile *)&d.words = from;
    *(volatile uint32_t *)&d.n = (uint32_t)(to - from);
    *(volatile uint32_t *)&d.zero = 0;
    const int rc = ((int (*)(const struct submit *))s->fn_submit)(&d);
    s->own++;
    s->rc_submit = (uint64_t)(int64_t)rc;
    return rc;
}
ENTRY("dcb") void *any_dcb_flip(struct list *l, int handle, int index, unsigned mode, int64_t arg)
{
    struct any *s = S;
    void *(*const flip)(void *, int, int, unsigned, int64_t) = (void *(*)(void *, int, int, unsigned, int64_t))s->fn_dcb_flip;
    s->dcb_flips++;
    if (s->magic == ANY_MAGIC) {
        const int may = arrive(s, handle, index);
        if (s->now >= 0 && s->sets[s->now].handle == handle) pace(s, handle);
        if (may && whole(l)) {
            const uint64_t need = s->longest + ANY_EXTRAS * 32 + 6 * 80;
            int n = 0, done = 0, shown = index;
            if ((uint64_t)(l->down - l->up) < need && l->grow) {
                s->grown++;
                ((int (*)(void *, uint32_t, void *))l->grow)(l, (uint32_t)need, (void *)l->context);
            }
            if (whole(l) && (uint64_t)(l->down - l->up) >= need) {
                uint32_t *const w = put(s, l->up, handle, index, &n, &shown);
                if (w) {
                    l->up = w;
                    flips(s, l, handle, n, arg);
                    if (!n) s->blind++;
                    if (shown != index) { s->last = index - s->sets[s->now].start; return flip(l, handle, shown, mode == 2 || mode == 3 || mode == 6 ? 1 : mode, arg); }
                    done = 1;
                }
            } else if (s->fn_submit && !s->large && l->up - l->bottom < 4096) { /* a small buffer just for the flip: ours goes ahead of it */
                s->pending_index = index; s->pending_mode = 1; s->pending_arg = arg; s->pending_from = (uint64_t)l->bottom;
                done = 1;
            } else s->no_room++;
            if (!done) s->gap = 1;
        } else s->gap = 1;
        if (s->now >= 0 && !s->pending_from) s->last = index - s->sets[s->now].start;
        if (may && (mode == 2 || mode == 3 || mode == 6)) mode = 1; /* on the refresh only: no tearing */
    }
    return flip(l, handle, index, mode, arg);
}
/* A list and the flips in a command buffer of ours. 1: it is on its way */
PART int go_ahead(struct any *s, int handle, int index, int64_t arg, int with_game)
{
    int n = 0, shown = index; /* without the game's flip here, that one is on its way with its own picture already */
    uint32_t *const from = own(s), *w = put(s, from, handle, index, &n, &shown);
    if (!w) return 0;
    struct list l;
    *(uint32_t *volatile *)&l.bottom = from; *(uint32_t *volatile *)&l.top = *(uint32_t *volatile *)&l.down = from + ANY_RING / 4;
    *(uint32_t *volatile *)&l.up = w; *(volatile uint64_t *)&l.grow = 0; *(volatile uint64_t *)&l.context = 0;
    void *(*const flip)(void *, int, int, unsigned, int64_t) = (void *(*)(void *, int, int, unsigned, int64_t))s->fn_dcb_flip;
    flips(s, &l, handle, n, arg);
    if (!n) s->blind++;
    if (with_game) flip(&l, handle, shown, 1, arg);
    if (send_own(s, from, *(uint32_t *volatile *)&l.up)) return 0;
    return 1;
}
ENTRY("cpu") int any_cpu_flip(int handle, int index, unsigned mode, int64_t arg)
{
    struct any *s = S;
    s->cpu_flips++;
    if (s->magic == ANY_MAGIC) {
        const int may = arrive(s, handle, index);
        if (s->now >= 0 && s->sets[s->now].handle == handle) pace(s, handle);
        const int sent = may && s->fn_submit && s->fn_dcb_flip && go_ahead(s, handle, index, arg, 1);
        if (!sent) s->gap = 1;
        if (s->now >= 0) s->last = index - s->sets[s->now].start;
        if (sent) return 0;
    }
    return ((int (*)(int, int, unsigned, int64_t))s->fn_cpu_flip)(handle, index, mode, arg);
}
ENTRY("submit") int any_submit(const struct submit *d)
{
    struct any *s = S;
    if (s->pending_from && d) {
        const uint64_t at = (uint64_t)d->words;
        if (at >= s->pending_from && at < s->pending_from + 4096 * 4) {
            s->pending_from = 0;
            if (!go_ahead(s, s->sets[s->now].handle, s->pending_index, s->pending_arg, 0)) s->gap = 1;
            s->last = s->pending_index - s->sets[s->now].start;
        }
    }
    return ((int (*)(const struct submit *))s->fn_submit)(d);
}
/* The game's own choice of output, often after its menu: with a forced 120 Hz it is led there, keeping its other wishes if it can. */
ENTRY("output") int any_output(int handle, unsigned mode, void *a, void *b, void *c)
{
    struct any *s = S;
    int (*const f)(int, unsigned, void *, void *, void *) = (int (*)(int, unsigned, void *, void *, void *))s->fn_output;
    if (s->magic == ANY_MAGIC) { s->game_mode = (int)mode; s->mode_calls++; }
    if (s->magic == ANY_MAGIC && s->force && mode != 15) {
        int (*const offers)(int, unsigned, void *, void *, void *) = (int (*)(int, unsigned, void *, void *, void *))s->fn_offers;
        int rc = -1;
        if (offers(handle, 15, a, b, c) > 0) rc = f(handle, 15, a, b, c);
        if (rc < 0 && (a || b || c) && offers(handle, 15, 0, 0, 0) > 0) rc = f(handle, 15, 0, 0, 0);
        s->rc_output = rc;
        if (rc >= 0) return rc;
    }
    return f(handle, mode, a, b, c);
}
/* Many games choose the size they draw at by the screen's. The first word of the status is its class: 2 is 4K, 1 is less. The size says
 * how much less; not every game believes one below 1080 lines. */
PART int state_of(struct any *s, uint64_t fn, int handle, uint32_t *to)
{
    const int rc = ((int (*)(int, uint32_t *))fn)(handle, to);
    if (s->magic != ANY_MAGIC) return rc;
    s->asked_size++;
    if (rc >= 0 && to && s->as_small && to[0] == 2) to[0] = 1;
    return rc;
}
ENTRY("state") int any_state(int handle, uint32_t *to) { struct any *s = S; return state_of(s, s->fn_state, handle, to); }
ENTRY("state_vrr") int any_state_vrr(int handle, uint32_t *to) { struct any *s = S; return state_of(s, s->fn_state_vrr, handle, to); }
ENTRY("size") int any_size(int handle, uint32_t *to)
{
    struct any *s = S;
    const int rc = ((int (*)(int, uint32_t *))s->fn_size)(handle, to);
    if (s->magic != ANY_MAGIC) return rc;
    s->asked_size++;
    if (rc >= 0 && to && s->as_small) for (int i = 0; i < 4; i += 2) if (to[i + 1] > (uint32_t)s->as_small) { to[i] = (uint32_t)s->as_small / 9 * 16; to[i + 1] = (uint32_t)s->as_small; }
    return rc;
}
/* Games ask for 30 Hz; while frames are added the output keeps its full rate. */
ENTRY("rate") int any_rate(int handle, int rate)
{
    struct any *s = S;
    s->rate = rate;
    if (s->magic == ANY_MAGIC && s->on) return 0;
    s->rate_set = 0;
    return ((int (*)(int, int))s->fn_rate)(handle, s->force && s->high && !rate ? 1 : rate);
}
