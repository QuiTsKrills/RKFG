/* What the hooks inside the game and the engine share: one page of the game's unused data.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define GAME        0x400000ULL
#define STATE_AT    (GAME + 0xDC86000)
#define STATE_MAGIC 0x3130304746474b52ULL /* "RKFGFG001" cut to eight bytes */
#define FORMAT_AT   (GAME + 0xE7BBA94)    /* the game's display format: 28 SDR, 24 HDR */
#define BUFFER0_AT  (GAME + 0xE3BEE20)    /* its two display buffers */
#define BUFFER1_AT  (GAME + 0xE3BEE40)
#define RESET_AT    (GAME + 0xE3BDD40)    /* raised while it rebuilds its display */
#define STAGING     0x100000u             /* data on its way to the GPU's memory */
#define LISTS       8                     /* two display buffers, three variants each; then one each with two added frames */
#define VARIANTS    3
#define LIST_BYTES  0x8000u
enum { ST_NEW = 0, ST_BUSY = 1, ST_LOADING = 3, ST_RUNNING = 5, ST_ENDING = 8, ST_ENDED = 9,
       ST_NO_MEMORY = -1, ST_NO_MAP = -2, ST_FORMAT = -4, ST_NO_STAGING = -5 };
struct state {
    uint64_t magic;
    /* system calls, looked up by the engine */
    uint64_t fn_memsize, fn_alloc, fn_map, fn_unmap, fn_release, fn_mmap, fn_sleep;
    uint64_t fn_flip, fn_wait, fn_rate, fn_flipstatus, fn_vblank, fn_status, fn_pad, fn_game_rate;
    /* memory */
    uint64_t size, va, staging;
    int64_t phys;
    int32_t stage, stop, after_stop, rc_alloc, rc_map, format;
    /* a piece on its way: staging[0..length) to va + offset */
    uint64_t copy_offset, copy_length;
    uint32_t copy_seq, copy_done;
    /* command lists */
    uint64_t off_lists, off_ui;
    uint32_t words[LISTS], history, ui[16];
    uint32_t needs_last; /* LSFG: the first added frame after a gap is not shown */
    uint32_t number_at[LISTS], number, gap; /* FSR: where a list takes the frame's number; one is left out after a frame without */
    int32_t extra_buffer, extra_buffer2;  /* display buffers the added frames go to */
    /* switches */
    int32_t on, rest, queue, frames;      /* frames: added per frame of the game, 1 or 2 */
    uint64_t min_ticks, released;
    /* output rate */
    int32_t rate_mode, rate_hooked, rate_tick, held_run, rate;
    /* 120 Hz: ask 1 = the engine wants it, 2 = answered: offered (above 0: yes) and rc (0: the output changed) */
    uint64_t fn_offers, fn_output;
    int32_t ask, offered, rc_output, fast; /* fast: the output runs at 120 Hz */
    int32_t four; /* 30 FPS with two added frames: the game's frame goes up twice, so all of it lasts four refreshes, always */
    uint32_t rate_held, vblanks;
    /* the display as it was when the lists were made; any change ends frame generation */
    uint64_t buffer0, buffer1;
    uint32_t reset, format_seen, display_changed;
    /* the system: 1 a window is over the game, 2 the game is in the background */
    uint32_t system, looks;
    /* controller */
    uint32_t pad_handle[4], pad_each[4], pad_now, pad_seen, shortcut;
    /* counters */
    uint64_t calls, added, no_room, bad_list, bad_index, no_wait;
    uint32_t grown, waits;
};
_Static_assert(sizeof(struct state) <= 0xF00, "the state page");
