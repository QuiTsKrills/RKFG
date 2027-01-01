/* Frame generation for games RKFG knows nothing of: what the hooks in such a game and the engine share.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define ANY_MARK   0x5245484554415453ULL /* stands in the hooks for the address of the shared page; the engine puts it in */
#define ANY_MAGIC  0x3130594e41474652ULL
#define ANY_PIECE  0x100000u
#define ANY_RING   0x8000u               /* bytes of one own command buffer */
/* put aside before the game takes its memory, in two blocks: a full one is more easily found so */
#define ANY_WORK   0x1600000u            /* for the generator, with the own command buffers behind it */
#define ANY_BLOCK  (ANY_WORK + 0x200000u)
#define ANY_PICTURE 0x2000000u           /* the added picture, up to 4K */
#define ANY_WORDS  (ANY_RING / 4 - 512)
enum { ANY_NEW = 0, ANY_TOOK = 1, ANY_READY = 2, ANY_NO_MEMORY = -1, ANY_GIVEN = -2 };
enum { ANY_SETS = 6, ANY_RINGS = 6, ANY_SPOTS = 8, ANY_EXTRAS = 5 };
/* What is made between two of the game's frames. A frame of the game lasts `length` refreshes; an added picture shows the moment at
 * which it is seen, so nothing moves unevenly. Which refreshes get a new picture, the last one being the game's:
 * 2 of 4: 2 4 - 3 of 4: 1 3 4 - 4 of 4: all - 2 of 3: 2 3 - 3 of 3: all - 2 of 2: all. In the others the one before stays. */
enum { PLAN_NONE, PLAN_HALF, PLAN_LATE, PLAN_THIRDS, PLAN_QUARTERS2, PLAN_QUARTERS3, ANY_PLANS };
static inline int any_plan(int length, int n) { return n < 2 ? PLAN_NONE : length == 2 || (length == 4 && n == 2) ? PLAN_HALF : length == 3 ? (n == 2 ? PLAN_LATE : PLAN_THIRDS) : n == 3 ? PLAN_QUARTERS2 : PLAN_QUARTERS3; }
struct any_set { int32_t handle, set, start, count, category, extra; uint32_t compressed, w, h; int32_t extras; uint64_t at[8], attribute[10]; };
struct any_list { uint16_t words; uint8_t spots, added, copied, slot, nth[ANY_SPOTS]; uint16_t at[ANY_SPOTS]; uint32_t size[ANY_SPOTS], base[ANY_SPOTS]; }; /* at: words that hold a table's address; it moves on by size for each pair of buffers. nth: writes the added picture of this number (from 1), and moves on by all pairs for each picture. copied: one of the pictures it writes, `slot` after the first, is the game's own once more, large if need be */
enum { NTH_LARGE = 0xff, NTH_USED = 0xfe }; /* nth, too: the step that makes the game's picture large, moving on by the game's buffer and the picture written; the one that only reads the game's buffer */
struct any {
    uint64_t magic;
    /* the system's; the first ones are what the hooks stand in for (0: the game does not use it) */
    uint64_t fn_memsize, fn_register, fn_dcb_flip, fn_cpu_flip, fn_rate, fn_submit, fn_allocate, fn_allocate_main, fn_available;
    uint64_t fn_alloc, fn_map, fn_unmap, fn_release, fn_mmap, fn_sleep, fn_wait, fn_status, fn_pending, fn_vblank, fn_offers, fn_output;
    uint64_t all; /* look: the memory there was when the game began */
    uint64_t game_bytes, fn_flexible, fn_flexible_left, asked, room_at, room_bytes /* the largest free piece when ours was taken */, fn_state, fn_state_vrr, fn_size;
    /* memory. picture_bytes: how large a picture fits; flexible: the work block is not from the game's large pool */
    int64_t phys, picture_phys[ANY_EXTRAS]; uint64_t va, staging, picture_at[ANY_EXTRAS], picture_bytes, largest, extra_at[ANY_EXTRAS]; int32_t pictures, pictures_wanted; int32_t flexible, rc_flexible; int32_t stage, rc_alloc, rc_map, tries; int32_t look; /* nothing is taken this time, only how the game takes its memory is seen */
    /* a piece on its way, as in shared.h */
    uint64_t copy_offset, copy_length; uint32_t copy_seq, copy_done;
    /* the game's display */
    struct any_set sets[ANY_SETS]; uint32_t sets_n;
    int32_t now, last;                  /* the set and buffer of the newest flip */
    uint32_t display;                   /* counts changes; frames are added while the engine's lists are for this one */
    uint32_t lists_for;
    int32_t rc_extra;                   /* registering the added picture with the game's */
    /* lists */
    uint64_t off_lists, off_clock, off_used; uint32_t used_x, used_y; /* squares of 128 pixels that are not black, one bit for each column and row */ int32_t large, last_large; /* the game's pictures are made large first; which of ours holds the newest */ struct any_list list[ANY_PLANS][2]; int32_t used; /* of the added pictures by the newest list */ uint32_t turn, gap, free /* the added picture that was shown longest ago */, longest; /* words of the longest list */
    /* switches */
    int32_t on, rest, queue, rate, rate_set, force; /* rate: the game's own wish; force: the output runs at 120 Hz from the start */ uint64_t min_ticks, released;
    uint32_t least, released_at; /* refreshes a frame lasts while nothing is added; when the last one came */
    uint32_t length, spare; int32_t turn_length, each; /* refreshes a frame of the game lasts on average, in 65536ths; what is left over; the newest one's; pictures it gets, itself included */
    uint64_t gpu_sum, gpu_last; uint32_t gpu_n; /* how long the lists take, in ticks of the GPU's clock (100 MHz) */
    int32_t ask, offered, rc_output, high; /* high: the output was measured at 120 Hz */ int32_t game_mode; uint32_t mode_calls, late, asked_size; int32_t as_small; /* the height of the screen the game is told of, 0 = the true one */
    uint32_t system;
    /* a frame whose list goes ahead of the game's own small command buffer */
    uint64_t pending_from; int32_t pending_index, pending_mode; int64_t pending_arg;
    uint32_t ring_next;
    /* counters */
    uint64_t calls, added, blind, no_room, bad_list, no_wait, own, rc_submit, looks; uint32_t vblanks, grown, waits, memory_calls, first_calls, given, dcb_flips, cpu_flips, other_handle;
};
/* a display buffer of this size */
static inline uint64_t any_picture(uint32_t w, uint32_t h) { return ((((w + 127ull) & ~127ull) * ((h + 127ull) & ~127ull) * 4 + 0x10000) + 0x1fffff) & ~0x1fffffull; }
_Static_assert(sizeof(struct any) <= 0xC80, "the shared page");
