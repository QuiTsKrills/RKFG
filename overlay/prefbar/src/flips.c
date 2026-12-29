/*
 * PrefBar 0.4.2 display-flip counter and frame statistics, extracted for RKFG.
 * Copyright (C) 2026 X1NONs and the authors named in CREDITS.md
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Source: src/ps5/telemetry/prefbar_telemetry.c. Modified 2026-12-28: only these
 * sections are kept, flips_poll(), flips_read() and flips_reset() added.
 */
#include "flips.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#define HIST 600
#define MAX_FLIPS_PER_POLL 8
#define STALE_NS 2000000000ull
#define DCE_WORDS 12            /* fields scanned: the first 0x60 bytes */
#define DCE_PREFERRED_WORD 1    /* flip counter at out + 8              */


#define DCE_IOCTL_ZERO 0x0000000080308217UL /* conventional zero extension */
#define DCE_IOCTL_SIGN 0xFFFFFFFF80308217UL /* PHU passes it sign-extended */
#define DCE_ARG0 0x10000000AULL
#define DCE_ARG1 0x8000000000ULL
/* Only DCE_WORDS * 8 bytes are used, but the kernel decides how much it
 * writes (0x80 bytes has been reported on 13.60), so leave head room. */
#define DCE_OUT_BYTES 0x100
typedef char dce_out_size_check[(DCE_OUT_BYTES >= DCE_WORDS * 8) ? 1 : -1];

struct dce_arg
{ /* must be 0x30 bytes          */
    uint64_t selector;
    uint64_t mask;
    uint64_t output;
    uint64_t reserved[3];
};
typedef char dce_arg_size_check[(sizeof(struct dce_arg) == 0x30) ? 1 : -1];

typedef struct
{
    int fd;
    int abi; /* 0 = unknown, 1 = zero-extended, 2 = sign-extended */
    int last_errno;
} dce_t;

static int dce_open(dce_t *d)
{
    if (d->fd >= 0)
        return 0;
    d->fd = open("/dev/dce", O_RDWR);
    if (d->fd < 0)
    {
        d->last_errno = errno;
        return -1;
    }
    return 0;
}

static int dce_ioctl_once(dce_t *d, unsigned long req, unsigned char *out)
{
    struct dce_arg a;
    memset(out, 0, DCE_OUT_BYTES);
    memset(&a, 0, sizeof a);
    a.selector = DCE_ARG0;
    a.mask = DCE_ARG1;
    a.output = (uint64_t)(uintptr_t)out;
    return ioctl(d->fd, req, &a);
}

/* returns 0 and the reply's first DCE_WORDS fields on success, -1 on failure */
static int dce_read(dce_t *d, uint64_t words[DCE_WORDS])
{
    unsigned char out[DCE_OUT_BYTES] = {0};
    if (dce_open(d) != 0)
        return -1;

    unsigned long req = (d->abi == 2) ? DCE_IOCTL_SIGN : DCE_IOCTL_ZERO;
    int rc = dce_ioctl_once(d, req, out);
    int err = rc < 0 ? errno : 0;

    /* some syscall paths reject the zero-extended value: retry sign-extended */
    if (rc < 0 && err == EINVAL && req != DCE_IOCTL_SIGN)
    {
        req = DCE_IOCTL_SIGN;
        rc = dce_ioctl_once(d, req, out);
        err = rc < 0 ? errno : 0;
    }
    if (rc < 0)
    {
        d->last_errno = err;
        if (err == EBADF || err == ENODEV || err == ENXIO)
        {
            /* The device/descriptor is no longer usable; reopen on the next
             * poll instead of retrying the stale descriptor forever. */
            close(d->fd);
            d->fd = -1;
        }
        return -1;
    }
    d->abi = (req == DCE_IOCTL_SIGN) ? 2 : 1;
    memcpy(words, out, DCE_WORDS * sizeof words[0]);
    return 0;
}
/* ------------------------------------------------ flip-counter field
 * Newer firmware keeps the flip counter at out + 8. On older firmware
 * (4.03 and 5.50 in issue #17, 4.51 in Common FPS for PS5) the ioctl still
 * succeeds but that field never moves, so FPS stays at "--"; Common FPS
 * found the counter at out + 0x10 on 4.51. Instead of a per-firmware
 * table, out + 8 stays the choice and the other fields are only examined
 * while it has not moved yet in the current game. Another field is taken
 * when it rises at a steady 10..250 per second for two half-second windows
 * in a row (the lower bound keeps small cycling values such as a buffer
 * index out); it is dropped again after three windows without movement or
 * as soon as out + 8 starts moving. Once out + 8 has moved in a game, it is
 * kept for the rest of that game, so firmware that already works behaves
 * exactly as before.
 */
#define DCE_PICK_WINDOW_NS 500000000ull     /* judge fields every 0.5 s   */
#define DCE_PICK_STALE_NS 3000000000ull     /* longer gap: start over      */
#define DCE_PICK_MIN_FPS 10.0               /* slowest rate adopted        */
#define DCE_PICK_MAX_FPS 250.0              /* faster is not a frame count */
#define DCE_PICK_STREAK 2                   /* good windows before a switch */
#define DCE_PICK_DRIFT_FPS 12.0             /* allowed change between them */
#define DCE_PICK_DROP 3                     /* bad windows before dropping */

typedef struct
{
    int word;           /* field used as the flip counter               */
    int preferred_ok;   /* out + 8 has moved in this game: keep it      */
    int have_base;
    unsigned bad;       /* bad windows in a row for a non-preferred field */
    uint64_t base_ns;
    uint64_t base[DCE_WORDS];
    unsigned streak[DCE_WORDS];
    double last_fps[DCE_WORDS];
} dce_pick_t;

static void dce_pick_reset(dce_pick_t *p)
{
    memset(p, 0, sizeof *p);
    p->word = DCE_PREFERRED_WORD;
}

static void dce_pick_rebase(dce_pick_t *p, const uint64_t words[DCE_WORDS], uint64_t t_ns)
{
    memcpy(p->base, words, sizeof p->base);
    p->base_ns = t_ns;
    p->have_base = 1;
}

/* 1 when the field rose by at least one at no more than DCE_PICK_MAX_FPS */
static int dce_pick_plausible(double fps)
{
    return fps >= DCE_PICK_MIN_FPS && fps <= DCE_PICK_MAX_FPS;
}

/* stricter test for adopting a field that is not in use yet */
static int dce_pick_candidate(double fps)
{
    return fps >= DCE_PICK_MIN_FPS && fps <= DCE_PICK_MAX_FPS;
}

/* Feeds one successful read. Returns 1 when p->word changed, so the caller
 * can restart its frame history instead of counting the jump between two
 * unrelated fields as frames. */
static int dce_pick_update(dce_pick_t *p, const uint64_t words[DCE_WORDS], uint64_t t_ns)
{
    if (!p->have_base || t_ns < p->base_ns)
    {
        dce_pick_rebase(p, words, t_ns);
        return 0;
    }
    const uint64_t dt = t_ns - p->base_ns;
    if (dt < DCE_PICK_WINDOW_NS)
        return 0;
    if (dt > DCE_PICK_STALE_NS)
    { /* reads stopped for a while: these deltas say nothing about frames */
        memset(p->streak, 0, sizeof p->streak);
        dce_pick_rebase(p, words, t_ns);
        return 0;
    }

    double fps[DCE_WORDS];
    for (int i = 0; i < DCE_WORDS; i++)
        fps[i] = words[i] >= p->base[i]
                     ? (double)(words[i] - p->base[i]) * 1e9 / (double)dt
                     : -1.0; /* went backwards: reset or not a counter */

    const int old = p->word;
    if (dce_pick_plausible(fps[DCE_PREFERRED_WORD]))
        p->preferred_ok = 1;

    if (p->preferred_ok)
    {
        p->word = DCE_PREFERRED_WORD;
    }
    else
    {
        if (p->word != DCE_PREFERRED_WORD)
        {
            if (dce_pick_plausible(fps[p->word]))
                p->bad = 0;
            else if (++p->bad >= DCE_PICK_DROP)
                p->word = DCE_PREFERRED_WORD;
        }
        if (p->word == DCE_PREFERRED_WORD)
        {
            int best = -1;
            for (int i = 0; i < DCE_WORDS; i++)
            {
                if (i == DCE_PREFERRED_WORD || !dce_pick_candidate(fps[i]))
                {
                    p->streak[i] = 0;
                    continue;
                }
                const double drift = fps[i] > p->last_fps[i] ? fps[i] - p->last_fps[i]
                                                             : p->last_fps[i] - fps[i];
                p->streak[i] = (p->streak[i] && drift <= DCE_PICK_DRIFT_FPS) ? p->streak[i] + 1 : 1;
                p->last_fps[i] = fps[i];
                if (p->streak[i] >= DCE_PICK_STREAK &&
                    (best < 0 || p->streak[i] > p->streak[best]))
                    best = i;
            }
            if (best >= 0)
            {
                p->word = best;
                p->bad = 0;
            }
        }
    }
    if (p->word != old)
        memset(p->streak, 0, sizeof p->streak);
    dce_pick_rebase(p, words, t_ns);
    return p->word != old;
}
/* ----------------------------------------------------- frame statistics */
typedef struct
{
    float ft_ms[HIST];
    int head, count;
    uint64_t last_flip_ns; /* time of the last observed counter change */
    uint64_t last_count;
    int have_count;
    uint64_t win_start_ns, win_start_count; /* 1 s window for headline FPS */
} stats_t;

static void stats_push(stats_t *s, float ms)
{
    s->ft_ms[s->head] = ms;
    s->head = (s->head + 1) % HIST;
    if (s->count < HIST)
        s->count++;
}

static void stats_update(stats_t *s, uint64_t count, uint64_t t_ns)
{
    if (!s->have_count)
    {
        s->have_count = 1;
        s->last_count = count;
        s->last_flip_ns = t_ns;
        s->win_start_ns = t_ns;
        s->win_start_count = count;
        return;
    }
    if (count < s->last_count)
    { /* counter reset / wrap */
        s->last_count = count;
        s->last_flip_ns = t_ns;
        s->win_start_ns = t_ns;
        s->win_start_count = count;
        return;
    }
    uint64_t flips = count - s->last_count;
    if (flips)
    {
        /* frametime is quantised by the poll interval; if several flips
         * happened between two polls, spread the interval evenly */
        const uint64_t observed_flips = flips;
        const uint64_t samples = observed_flips > MAX_FLIPS_PER_POLL
                                     ? MAX_FLIPS_PER_POLL
                                     : observed_flips;
        /* Divide by the real counter delta; cap only the number of samples
         * inserted after a delayed poll. Otherwise a one-second sampler stall
         * turns into eight fabricated 125 ms hitches. */
        const float ms =
            (float)(t_ns - s->last_flip_ns) / 1e6f / (float)observed_flips;
        for (uint64_t i = 0; i < samples; i++)
            stats_push(s, ms);
        s->last_count = count;
        s->last_flip_ns = t_ns;
    }
}

static int cmp_desc(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return (x < y) - (x > y);
}

typedef struct
{
    double fps, avg_ms, low1_fps, max_ms;
    int samples, hitches, idle;
} report_t;

static report_t stats_report(stats_t *s, uint64_t count, uint64_t t_ns)
{
    report_t r;
    memset(&r, 0, sizeof r);
    uint64_t dt = t_ns - s->win_start_ns;
    if (dt > 0 && count >= s->win_start_count)
        r.fps = (double)(count - s->win_start_count) * 1e9 / (double)dt;
    s->win_start_ns = t_ns;
    s->win_start_count = count;

    r.idle = (t_ns - s->last_flip_ns) > STALE_NS;
    r.samples = s->count;
    if (s->count >= 2)
    {
        float tmp[HIST];
        double sum = 0.0;
        memcpy(tmp, s->ft_ms, sizeof(float) * (size_t)s->count);
        for (int i = 0; i < s->count; i++)
            sum += tmp[i];
        r.avg_ms = sum / s->count;
        /* hitch = frame took > 2x the average and > 20 ms (in the window) */
        for (int i = 0; i < s->count; i++)
            if (tmp[i] > 2.0 * r.avg_ms && tmp[i] > 20.0f)
                r.hitches++;
        qsort(tmp, (size_t)s->count, sizeof(float), cmp_desc);
        int k = s->count / 100;
        if (k < 1)
            k = 1;
        double worst = 0.0;
        for (int i = 0; i < k; i++)
            worst += tmp[i];
        worst /= k;
        r.low1_fps = worst > 0.0 ? 1000.0 / worst : 0.0;
        r.max_ms = tmp[0];
    }
    return r;
}

static dce_t g_dce = {-1, 0, 0};
static dce_pick_t g_pick = {DCE_PREFERRED_WORD};
static stats_t g_stats;
static uint64_t g_last;

void flips_reset(void)
{
    if (g_dce.fd >= 0)
        close(g_dce.fd);
    g_dce.fd = -1;
    g_dce.abi = 0;
    memset(&g_stats, 0, sizeof g_stats);
    g_last = 0;
    dce_pick_reset(&g_pick);
}

int flips_poll(uint64_t t_ns)
{
    uint64_t words[DCE_WORDS];
    if (dce_read(&g_dce, words) != 0)
        return -1;
    if (dce_pick_update(&g_pick, words, t_ns))
        memset(&g_stats, 0, sizeof g_stats);
    const uint64_t before = g_stats.last_flip_ns;
    g_last = words[g_pick.word];
    stats_update(&g_stats, g_last, t_ns);

    /* Sleep through most of a frame, then look every millisecond. That needs
     * fewer reads than a fixed 2 ms and times each flip twice as precisely. */
    if (g_stats.last_flip_ns != before)
    {
        float shortest = 36.0f;
        for (int i = 1; i <= 4 && i <= g_stats.count; i++)
        {
            const float ms = g_stats.ft_ms[(g_stats.head + HIST - i) % HIST];
            if (ms < shortest)
                shortest = ms;
        }
        return g_stats.count ? 1 + (int)(shortest * 700.0f) : 1000;
    }
    const uint64_t quiet = t_ns - g_stats.last_flip_ns;
    return quiet > 1000000000ull ? 50000 : quiet > 100000000ull ? 5000 : 1000;
}

flips_t flips_read(uint64_t t_ns)
{
    const report_t r = stats_report(&g_stats, g_last, t_ns);
    flips_t out = {-1, -1, -1};
    if (r.idle || r.fps < 1 || r.fps > 250)
        return out;
    out.fps = r.fps;
    if (r.samples >= 2)
        out.ms = r.avg_ms;
    if (r.samples >= 100)
        out.low = r.low1_fps;
    return out;
}
