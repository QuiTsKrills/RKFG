/* Frame generation for games RKFG knows nothing of: what the hooks in such a game and the engine share.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define ANY_MARK   0x5245484554415453ULL /* stands in the hooks for the address of the shared page; the engine puts it in */
#define ANY_MAGIC  0x3130594e41474652ULL
#define ANY_PIECE  0x100000u
#define ANY_RING   0x8000u               /* bytes of one own command buffer */
/* put aside before the game takes its memory, in two blocks: a full one is more easily found so */
#define ANY_WORK   0x1400000u            /* for the generator, with the own command buffers behind it */
#define ANY_BLOCK  (ANY_WORK + 0x200000u)
#define ANY_PICTURE 0x2000000u           /* the added picture, up to 4K */
#define ANY_WORDS  (ANY_RING / 4 - 512)
enum { ANY_NEW = 0, ANY_TOOK = 1, ANY_READY = 2, ANY_NO_MEMORY = -1, ANY_GIVEN = -2 };
enum { ANY_SETS = 6, ANY_RINGS = 6, ANY_SPOTS = 4, ANY_EXTRAS = 3 };
/* What is made between two of the game's frames. A frame of the game lasts `slots` refreshes; an added picture shows the moment at
 * which it is seen, so nothing moves unevenly. Which refreshes get a new picture, the last one being the game's:
 * 2 of 4: 2 4 - 3 of 4: 1 3 4 - 4 of 4: all - 2 of 3: 2 3 - 3 of 3: all - 2 of 2: all. In the others the one before stays. */
enum { PLAN_NONE, PLAN_HALF, PLAN_LATE, PLAN_THIRDS, PLAN_QUARTERS2, PLAN_QUARTERS3, ANY_PLANS };
static inline int any_plan(int slots, int n) { return n < 2 ? PLAN_NONE : slots == 2 || (slots == 4 && n == 2) ? PLAN_HALF : slots == 3 ? (n == 2 ? PLAN_LATE : PLAN_THIRDS) : n == 3 ? PLAN_QUARTERS2 : PLAN_QUARTERS3; }
struct any_set { int32_t handle, set, start, count, category, extra; uint32_t compressed, w, h; int32_t extras; uint64_t at[8], attribute[10]; };
struct any_list { uint32_t words, spots, at[ANY_SPOTS], size[ANY_SPOTS], base[ANY_SPOTS]; }; /* at: words that hold a table's address; it moves on by size for each pair of buffers */
struct any {
    uint64_t magic;
    /* the system's; the first ones are what the hooks stand in for (0: the game does not use it) */
    uint64_t fn_memsize, fn_register, fn_dcb_flip, fn_cpu_flip, fn_rate, fn_submit, fn_allocate, fn_allocate_main, fn_available;
    uint64_t fn_alloc, fn_map, fn_unmap, fn_release, fn_mmap, fn_sleep, fn_wait, fn_status, fn_pending, fn_vblank, fn_offers, fn_output;
    uint64_t fn_flexible;
    /* memory. picture_bytes: how large a picture fits; flexible: the work block is not from the game's large pool */
    int64_t phys, picture_phys[ANY_EXTRAS]; uint64_t va, staging, picture_at[ANY_EXTRAS], picture_bytes, largest, extra_at[ANY_EXTRAS]; int32_t pictures, pictures_wanted; int32_t flexible, rc_flexible; int32_t stage, rc_alloc, rc_map, tries;
    /* a piece on its way, as in shared.h */
    uint64_t copy_offset, copy_length; uint32_t copy_seq, copy_done;
    /* the game's display */
    struct any_set sets[ANY_SETS]; uint32_t sets_n;
    int32_t now, last;                  /* the set and buffer of the newest flip */
    uint32_t display;                   /* counts changes; frames are added while the engine's lists are for this one */
    uint32_t lists_for;
    int32_t rc_extra;                   /* registering the added picture with the game's */
    /* lists */
    uint64_t off_lists; struct any_list list[ANY_PLANS][2]; uint32_t turn, gap, longest; /* words of the longest list */
    /* switches */
    int32_t on, rest, queue, rate, rate_set, force; /* rate: the game's own wish; force: the output runs at 120 Hz from the start */ uint64_t min_ticks, released;
    int32_t slots; uint32_t share, owed; /* pictures a refresh gets, in 65536ths */
    int32_t ask, offered, rc_output, high; /* high: the output was measured at 120 Hz */ int32_t game_mode; uint32_t mode_calls, late;
    uint32_t system;
    /* a frame whose list goes ahead of the game's own small command buffer */
    uint64_t pending_from; int32_t pending_index, pending_mode; int64_t pending_arg;
    uint32_t ring_next;
    /* counters */
    uint64_t calls, added, blind, no_room, bad_list, no_wait, own, rc_submit, looks; uint32_t vblanks, grown, waits, memory_calls, first_calls, given, dcb_flips, cpu_flips, other_handle;
};
/* a display buffer of this size */
static inline uint64_t any_picture(uint32_t w, uint32_t h) { return ((((w + 127ull) & ~127ull) * ((h + 127ull) & ~127ull) * 4 + 0x10000) + 0x1fffff) & ~0x1fffffull; }
_Static_assert(sizeof(struct any) <= 0xC00, "the shared page");
