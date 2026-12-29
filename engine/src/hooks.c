/* The code that runs inside the game: at its flip, its controller read and its frame rate request.
 * The flip hook puts the ready command list for the frame into the game's own list, shows the added frame and
 * then the game's. Credits: THIRD_PARTY_NOTICES.txt.
 * No data, no calls but through the state page. SPDX-License-Identifier: GPL-3.0-or-later */
#include "shared.h"
#define S ((struct state *)STATE_AT)
#define PART static __attribute__((noinline))
#define FENCE() __asm__ volatile("" : : : "memory")
struct list { uint32_t *bottom, *top, *up, *down; uint64_t grow, context; };

static inline uint64_t ticks(void)
{
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return (uint64_t)hi << 32 | lo;
}
PART void take_memory(struct state *s)
{
    s->stage = ST_BUSY;
    s->format = *(volatile uint8_t *)FORMAT_AT;
    if (s->format != 28 && s->format != 24) { s->stage = ST_FORMAT; return; }
    int64_t phys = 0;
    void *at = 0;
    s->rc_alloc = ((int (*)(int64_t, int64_t, uint64_t, uint64_t, int, int64_t *))s->fn_alloc)(
        0, (int64_t)((uint64_t (*)(void))s->fn_memsize)(), s->size, 0x200000, 12, &phys);
    if (s->rc_alloc < 0) { s->stage = ST_NO_MEMORY; return; }
    s->rc_map = ((int (*)(void **, uint64_t, int, int, int64_t, uint64_t))s->fn_map)(&at, s->size, 0x33, 0, phys, 0x200000);
    if (s->rc_map < 0) {
        ((int (*)(int64_t, uint64_t))s->fn_release)(phys, s->size);
        s->stage = ST_NO_MAP;
        return;
    }
    s->phys = phys;
    s->va = (uint64_t)at;
    const int64_t staging = (int64_t)((void *(*)(void *, uint64_t, int, int, int, int64_t))s->fn_mmap)(0, STAGING, 3, 0x1002, -1, 0);
    if (!staging || staging == -1) {
        ((int (*)(void *, uint64_t))s->fn_unmap)(at, s->size);
        ((int (*)(int64_t, uint64_t))s->fn_release)(phys, s->size);
        s->va = 0;
        s->phys = 0;
        s->stage = ST_NO_STAGING;
        return;
    }
    s->staging = (uint64_t)staging;
    s->stage = ST_LOADING;
}
PART void copy_piece(struct state *s)
{
    if (s->staging && s->copy_length <= STAGING && s->copy_offset + s->copy_length <= s->size) {
        const volatile uint64_t *from = (const volatile uint64_t *)s->staging;
        volatile uint64_t *to = (volatile uint64_t *)(s->va + s->copy_offset);
        for (uint64_t i = 0; i < s->copy_length / 8; i++) to[i] = from[i];
    }
    FENCE();
    s->copy_done = s->copy_seq;
}
PART void give_back(struct state *s)
{
    s->stage = ST_ENDING;
    if (s->staging) ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->staging, STAGING);
    if (s->va) ((int (*)(void *, uint64_t))s->fn_unmap)((void *)s->va, s->size);
    if (s->phys) ((int (*)(int64_t, uint64_t))s->fn_release)(s->phys, s->size);
    s->staging = s->va = 0;
    s->phys = 0;
    s->stage = ST_ENDED;
}
static inline int whole(const struct list *l) { return l->up && l->down && l->up >= l->bottom && l->up <= l->down; }
/* The frame's command list into the game's own. 1: it is in. */
PART int add_list(struct state *s, struct list *l, int handle, int index, int two)
{
    if (index < 0 || index > 1) { s->bad_index++; return 0; }
    const uint32_t which = two ? 2 * VARIANTS + (uint32_t)index : (uint32_t)index * VARIANTS + s->history % VARIANTS, n = s->words[which];
    if (!n || n * 4 > LIST_BYTES) return 0;
    if (!whole(l)) { s->bad_list++; return 0; }
    volatile uint32_t *ui = (volatile uint32_t *)(s->va + s->off_ui);
    for (int i = 0; i < 16; i++) ui[i] = s->ui[i];
    const uint64_t need = n + (two ? 64 + 256 : 32 + 128); /* the waits, and room for the flips */
    if ((uint64_t)(l->down - l->up) < need && l->grow >= GAME && l->grow < GAME + 0x9000000 && l->context) {
        s->grown++; /* asks the game for the next block, as the game does itself */
        ((int (*)(void *, uint32_t, void *))l->grow)(l, (uint32_t)need, (void *)l->context);
        if (!whole(l)) { s->bad_list++; return 0; }
    }
    if ((uint64_t)(l->down - l->up) < need) { s->no_room++; return 0; }
    /* the added frame's buffer must have left the screen before it is written */
    uint32_t *w = l->up;
    const uint32_t rc = ((uint32_t (*)(uint32_t **, uint32_t, uint32_t, uint32_t, int))s->fn_wait)(&w, 32, 0, (uint32_t)handle, s->extra_buffer);
    if (rc || w != l->up + 32) { s->no_wait++; return 0; }
    if (two && (((uint32_t (*)(uint32_t **, uint32_t, uint32_t, uint32_t, int))s->fn_wait)(&w, 32, 0, (uint32_t)handle, s->extra_buffer2) || w != l->up + 64)) { s->no_wait++; return 0; }
    const volatile uint32_t *from = (const volatile uint32_t *)(s->va + s->off_lists + (uint64_t)which * LIST_BYTES);
    for (uint32_t i = 0; i < n; i++) w[i] = from[i];
    if (s->number_at[which]) {
        s->number += s->gap ? 2 : 1;
        w[s->number_at[which] + 5] = w[s->number_at[which] + 12] = s->number;
    }
    s->gap = 0;
    s->history++;
    l->up = w + n;
    return 1;
}
PART void ask_system(struct state *s)
{
    volatile uint8_t t[512];
    for (uint32_t i = 0; i < sizeof t; i++) t[i] = 0;
    if (((int (*)(volatile uint8_t *))s->fn_status)(t) == 0) s->system = (t[4] ? 1u : 0u) | (t[5] ? 2u : 0u);
    s->looks++;
}
/* Holds the game while too many frames wait for the screen, and never lets it run ahead of 30 FPS. */
PART uint32_t pace(struct state *s, int handle)
{
    uint64_t st[16], vb[8];
    uint32_t waited = 0;
    for (int i = 0; i < 16; i++) ((volatile uint64_t *)st)[i] = 0;
    for (int i = 0; i < 8; i++) ((volatile uint64_t *)vb)[i] = 0;
    const uint64_t status = s->fn_flipstatus;
    if (!status) return 0;
    ((int (*)(int, uint64_t *))status)(handle, st);
    if (s->fn_vblank && !((int (*)(int, uint64_t *))s->fn_vblank)(handle, vb)) s->vblanks = (uint32_t)vb[0];
    if (s->queue <= 0 || !s->rate_mode) return 0;
    uint64_t now = ticks();
    while (((int32_t)(st[6] >> 32) > s->queue || now - s->released < s->min_ticks) && waited < 40000) {
        ((int (*)(unsigned))s->fn_sleep)(500);
        waited += 500;
        for (int i = 0; i < 16; i++) ((volatile uint64_t *)st)[i] = 0;
        ((int (*)(int, uint64_t *))status)(handle, st);
        now = ticks();
    }
    s->released = now;
    if (waited) s->waits++;
    return waited;
}
PART void run(struct state *s, struct list *l, int handle, int index, unsigned mode, int64_t arg)
{
    void *(*const flip)(void *, int, int, unsigned, int64_t) = (void *(*)(void *, int, int, unsigned, int64_t))s->fn_flip;
    if (s->ask == 1) { /* once; it takes effect a moment later and the engine measures it */
        s->offered = ((int (*)(int, unsigned, void *, void *, void *))s->fn_offers)(handle, 15, 0, 0, 0);
        s->rc_output = s->offered > 0 ? ((int (*)(int, unsigned, void *, void *, void *))s->fn_output)(handle, 15, 0, 0, 0) : -1;
        s->ask = 2;
    }
    const int adding = s->on && !s->rest && !(s->system & 2), two = adding && s->frames == 2;
    const int rate = s->fast && !two; /* two flips a frame on a 120 Hz output: each stays for two refreshes */
    const int blind = s->needs_last && s->gap; /* nothing of the frame before: this one only fills it in */
    const uint32_t held = pace(s, handle);
    /* The output stays at 60 Hz. The game may put it back to 30 (menus, cutscenes); then it is asked for again. */
    s->held_run = held >= 8000 ? s->held_run + 1 : 0;
    if (s->rate_mode != 1 || rate != s->rate || (!s->rate_hooked && (s->held_run >= 4 || ++s->rate_tick >= 300))) {
        ((int (*)(int, int))s->fn_rate)(handle, rate);
        s->rate = rate;
        s->rate_mode = 1;
        s->rate_tick = s->held_run = 0;
    }
    if (blind && adding && add_list(s, l, handle, index, two)) {
        if (whole(l) && l->down - l->up >= 96) flip(l, handle, index, mode, arg);
    } else if (two && add_list(s, l, handle, index, 1)) {
        s->added += 2;
        flip(l, handle, s->extra_buffer, mode, arg);
        flip(l, handle, s->extra_buffer2, mode, arg);
        if (s->four && whole(l) && l->down - l->up >= 96) flip(l, handle, index, mode, arg);
    } else if (adding && add_list(s, l, handle, index, 0)) {
        s->added++;
        flip(l, handle, s->extra_buffer, mode, arg);
    } else if (index >= 0 && index <= 1 && whole(l) && l->down - l->up >= 96) {
        s->gap = 1;
        flip(l, handle, index, mode, arg); /* no added frame: the game's is shown twice */
    }
}
__attribute__((section(".text.entry"), used)) void *hook_flip(struct list *l, int handle, int index, unsigned mode, int64_t arg)
{
    struct state *s = S;
    s->calls++;
    if (s->magic == STATE_MAGIC) {
        if (mode == 2 || mode == 3 || mode == 6) mode = 1; /* on the refresh only: no tearing */
        if (!(s->calls & 7) && s->fn_status) ask_system(s);
        if (s->stage == ST_RUNNING && !s->stop &&
            (*(volatile uint64_t *)BUFFER0_AT != s->buffer0 || *(volatile uint64_t *)BUFFER1_AT != s->buffer1 ||
             *(volatile uint8_t *)RESET_AT != s->reset || *(volatile uint8_t *)FORMAT_AT != s->format_seen)) {
            s->display_changed = 1;
            s->stop = 1;
        }
        if (s->stop) {
            if (s->stage == ST_LOADING || s->stage == ST_RUNNING) {
                if (s->rate_mode == 1) { ((int (*)(int, int))s->fn_rate)(handle, 1); s->rate_mode = 0; }
                if (++s->after_stop >= 8) give_back(s); /* no list of ours is on the GPU any more */
            }
        } else if (s->stage == ST_NEW) {
            take_memory(s);
        } else if (s->stage == ST_LOADING || s->stage == ST_RUNNING) {
            if (s->copy_seq != s->copy_done) copy_piece(s);
            if (s->stage == ST_RUNNING) run(s, l, handle, index, mode, arg);
        }
    }
    return ((void *(*)(void *, int, int, unsigned, int64_t))s->fn_flip)(l, handle, index, mode, arg);
}
/* Notes the buttons for the shortcut, and keeps the shortcut itself from the game. */
__attribute__((section(".text.hook_pad"), used)) int hook_pad(int handle, uint8_t *data)
{
    struct state *s = S;
    const int rc = ((int (*)(int, uint8_t *))s->fn_pad)(handle, data);
    const uint32_t key = (uint32_t)handle + 1;
    int k = 0;
    while (k < 4 && s->pad_handle[k] != key) k++;
    if (k == 4) { k = 0; while (k < 3 && s->pad_handle[k]) k++; }
    s->pad_handle[k] = key;
    const uint32_t b = rc == 0 && data ? *(uint32_t *)data : 0;
    s->pad_each[k] = b;
    s->pad_now = s->pad_each[0] | s->pad_each[1] | s->pad_each[2] | s->pad_each[3];
    s->pad_seen++;
    if (b && s->shortcut && (b & s->shortcut) == s->shortcut) {
        *(uint32_t *)data = b & 0x80000000u;
        data[4] = data[5] = data[6] = data[7] = 0x80;
        data[8] = data[9] = 0;
    }
    return rc;
}
/* Menus and cutscenes ask for 30 Hz; while frames are added the output stays at 60. */
__attribute__((section(".text.hook_rate"), used)) int hook_rate(int handle, int rate)
{
    struct state *s = S;
    if (s->magic == STATE_MAGIC && s->stage == ST_RUNNING && !s->stop && s->rate_mode == 1 && rate) { s->rate_held++; return 0; }
    return ((int (*)(int, int))s->fn_game_rate)(handle, rate);
}
