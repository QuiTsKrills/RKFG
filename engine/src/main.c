/* RKFG's frame generation engine for one run of the game: waits for it to open, prepares it, puts the frame hooks in
 * and looks after them until the game closes. RKFG starts the next one.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include "fsr.h"
#include "lsfg.h"
#include "../data/fsr.h"
#include "textures.h"
#include "hooks_code.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define FIELD(f) (STATE_AT + offsetof(struct state, f))
#define CODE_AT (GAME + 0x9ec8ec0) /* zero padding at the end of the game's constants */
#define FLIP_CALL (GAME + 0x852213b)
#define FLIP_SLOT (GAME + 0xa3eb6c0)
#define PAD_SLOT (GAME + 0xa3ea780)
#define RATE_SLOT (GAME + 0xa3eaab8)
#define SHORTCUT 0xc80u /* L1 + R1 + Left */
extern const uint8_t fsr_programs[], fsr_programs_end[];
extern const uint8_t programs[], programs_end[], weights[], weights_end[], guard_code[], guard_code_end[],
                     guard_third[], guard_third_end[], guard_thirds[], guard_thirds_end[];
_Static_assert(CODE_AT + sizeof HOOKS <= GAME + 0x9ecc000, "hooks");

static pid_t game;
static struct state live;          /* copy of the page in the game */
static struct picture picture;
static struct search search;
static uint32_t copies;
static int fsr, asked;             /* the generator whose lists are in use, and the one asked for */
static int lifted;                 /* the game may run at 40 FPS */
static uint64_t millisecond;       /* of the processor's clock */
static int refresh(void) { return peek(game, STATE_AT, &live, sizeof live); }
#define SET(field, ...) do { live.field = __VA_ARGS__; poke(game, FIELD(field), &live.field, sizeof live.field); } while (0)

/* why: short, for the page; detail: for the log */
static int give_up(const char *why, const char *detail)
{
    if (game_life(game) == GONE) { say("the game closed: %s", detail); return 0; }
    say("stopped: %s", detail);
    report(FAILED, why); /* RKFG shows it on its page */
    return 0;
}
/* ---- the game's display */
struct display { uint64_t buffer[2]; uint32_t record; uint8_t reset, format; };
static int read_display(struct display *d)
{
    memset(d, 0, sizeof *d);
    return peek(game, BUFFER0_AT, &d->buffer[0], 8) || peek(game, BUFFER1_AT, &d->buffer[1], 8) || peek(game, RECORD, &d->record, 4) ||
           peek(game, RESET_AT, &d->reset, 1) || peek(game, FORMAT_AT, &d->format, 1);
}
/* While it starts, the game may switch between SDR and HDR and rebuild its buffers. They have to rest for eight seconds,
 * which pass while it is still loading. */
static int display_ready(struct display *d)
{
    struct display last;
    memset(&last, 0, sizeof last);
    double since = now();
    const double from = since;
    for (;; nap(250)) {
        if (game_life(game) == GONE) return 0;
        if (read_display(d) || memcmp(d, &last, sizeof last) || !d->buffer[0] || !d->buffer[1] || d->reset || d->record != 2 || (d->format != 24 && d->format != 28)) {
            last = *d;
            since = now();
        }
        if (now() - since >= 8) return 1;
        if (now() - from > 180) { say("display: buffers %llx %llx record %u reset %u format %u", (unsigned long long)d->buffer[0], (unsigned long long)d->buffer[1], d->record, d->reset, d->format); return -1; }
    }
}
/* ---- data on its way to the GPU: into the staging area, from where the flip hook copies it on */
static int send(uint64_t offset, const void *from, uint32_t n, const char *what)
{
    for (uint32_t done = 0; done < n;) {
        const uint32_t part = n - done < STAGING ? n - done : STAGING;
        const uint64_t place[2] = {offset + done, (part + 7) & ~7ULL};
        if (refresh() || live.stop || !live.staging || (live.stage != ST_LOADING && live.stage != ST_RUNNING)) { say("%s: the game no longer takes data (stage %d)", what, live.stage); return -1; }
        copies++;
        if (poke(game, live.staging, (const uint8_t *)from + done, part) || poke(game, FIELD(copy_offset), place, 16) || poke(game, FIELD(copy_seq), &copies, 4)) { say("%s: not written", what); return -1; }
        uint32_t seen = copies - 1;
        for (const double t = now(); seen != copies && now() - t < 5;) { nap(2); if (peek(game, FIELD(copy_done), &seen, 4)) break; }
        if (seen != copies) { say("%s: the game drew nothing for 5 s", what); return -1; }
        done += part;
    }
    return 0;
}
/* The generator to use: MihawkGen where the user's LSFG file is missing or damaged */
static int choose_generator(void)
{
    static void *file;
    asked = wish.fsr;
    if (asked != 2) return asked;
    FILE *f = fopen(LSFG_FILE, "rb");
    if (!f) { say("LSFG: no file at " LSFG_FILE); return 0; }
    free(file);
    file = malloc(LSFG_MOST + 4);
    const uint32_t n = file ? (uint32_t)fread(file, 1, LSFG_MOST + 4, f) : 0;
    fclose(f);
    if (lsfg_open(file, n, 3840, 2160) == 1) return 2;
    say("LSFG: the file is damaged or for another version (%u bytes)", n);
    return 0;
}
static int send_lists(void)
{
    static uint8_t lists[LISTS * LIST_BYTES] __attribute__((aligned(8)));
    const uint32_t size = (uint32_t)table_count() * TABLE;
    uint8_t *tables = calloc(1, size);
    if (!tables) return -1;
    memcpy(picture.from_game, search.found, sizeof picture.from_game);
    make_tables(&picture, tables);
    memset(lists, 0, sizeof lists);
    memset(live.number_at, 0, sizeof live.number_at);
    for (int i = 0; i < 2 * VARIANTS; i++) live.words[i] = make_list(&picture, (uint32_t *)(lists + i * LIST_BYTES), i / VARIANTS, i % VARIANTS);
    for (int k = 0; k < 2; k++) live.words[2 * VARIANTS + k] = picture.extra2 ? make_list2(&picture, (uint32_t *)(lists + (2 * VARIANTS + k) * LIST_BYTES), k) : 0;
    static uint8_t fsr_tables[FSR_TABLES_SIZE] __attribute__((aligned(8))), fsr_blocks[FSR_BLOCKS_SIZE] __attribute__((aligned(8)));
    static uint8_t *own; /* for LSFG */
    uint32_t own_size = 0;
    if (fsr == 2) {
        if (!own && !(own = malloc(LSFG_ROOM))) { free(tables); return -1; }
        own_size = make_lsfg_data(&picture, own);
        memset(lists, 0, sizeof lists);
        for (int i = 0; i < LISTS; i++) {
            const int two = i >= 2 * VARIANTS;
            live.words[i] = two && !picture.extra2 ? 0 : make_lsfg(&picture, (uint32_t *)(lists + i * LIST_BYTES), two ? i & 1 : i / VARIANTS, two ? i & 1 : i / VARIANTS, 1 + two);
        }
    }
    if (fsr == 1) {
        struct fsr_out out = {fsr_tables, fsr_blocks};
        memset(lists, 0, sizeof lists);
        for (int added = 1; added <= (picture.extra2 ? 2 : 1); added++)
            for (int k = 0; k < 2; k++) {
                const int i = added == 2 ? 2 * VARIANTS + k : k * VARIANTS;
                live.words[i] = make_fsr(&picture, (uint32_t *)(lists + i * LIST_BYTES), &out, k, added, &live.number_at[i]);
                for (int h = 1; added == 1 && h < VARIANTS; h++) {
                    memcpy(lists + (i + h) * LIST_BYTES, lists + i * LIST_BYTES, live.words[i] * 4);
                    live.words[i + h] = live.words[i];
                    live.number_at[i + h] = live.number_at[i];
                }
            }
    }
    uint32_t words[LISTS], number_at[LISTS];
    memcpy(words, live.words, sizeof words);
    memcpy(number_at, live.number_at, sizeof number_at);
    const uint32_t needs_last = fsr == 2;
    poke(game, FIELD(needs_last), &needs_last, 4);
    const int bad = (own_size && send(OFF_LSFG, own, own_size, "LSFG programs and tables")) || (fsr == 1 && (send(OFF_FSR_TABLES, fsr_tables, sizeof fsr_tables, "tables") || send(OFF_FSR_BLOCKS, fsr_blocks, sizeof fsr_blocks, "blocks"))) || send(OFF_TABLES, tables, size, "tables") || send(OFF_LISTS, lists, sizeof lists, "lists");
    free(tables);
    if (!bad) { memcpy(live.words, words, sizeof words); poke(game, FIELD(words), words, sizeof words); memcpy(live.number_at, number_at, sizeof number_at); poke(game, FIELD(number_at), number_at, sizeof number_at); }
    return bad;
}
/* What only one generator needs. Their images share the same memory. */
static int send_generator(void)
{
    static uint8_t zero[0x140000];
    if (fsr == 2) {
        for (uint32_t at = 0; at < lsfg_empty(); at += sizeof zero)
            if (send(OFF_IMAGES + at, zero, lsfg_empty() - at < sizeof zero ? lsfg_empty() - at : sizeof zero, "LSFG images")) return -1;
        return 0;
    }
    if (!fsr) return send(OFF_IMAGES + IMAGES[BLACK].offset, zero, IMAGES[BLACK].size, "black") ||
                     send(OFF_IMAGES + IMAGES[WEIGHTS_IMAGE].offset, weights, (uint32_t)(weights_end - weights), "weights");
    const uint32_t size = (uint32_t)(fsr_programs_end - fsr_programs);
    uint32_t tags[256], *code = malloc(size);
    if (!code) return -1;
    memcpy(code, fsr_programs, size);
    place_code(code, FSR_ADDRESS_WORDS, sizeof FSR_ADDRESS_WORDS / 4, picture.va);
    fsr_start(tags);
    const int bad = fsr_end() > OFF_IMAGES + IMAGES[COUNTERS].offset || fsr_small() > sizeof zero || send(OFF_FSR_CODE, code, size, "FSR programs") ||
                    send(OFF_FSR_DATA, zero, 0x1000, "FSR data") || send(OFF_FSR_TAGS, tags, sizeof tags, "FSR data") || send(OFF_IMAGES, zero, (uint32_t)fsr_small(), "FSR images");
    free(code);
    return bad;
}
static int send_all(void)
{
    static uint8_t zero[0x10000];
    fsr = choose_generator();
    const uint32_t size = (uint32_t)(programs_end - programs);
    uint32_t *code = malloc(size);
    if (!code) return -1;
    static uint8_t guards[3 * GUARD_ROOM] __attribute__((aligned(4)));
    const uint8_t *const from[3] = {guard_code, guard_third, guard_thirds}, *const to[3] = {guard_code_end, guard_third_end, guard_thirds_end};
    uint32_t guard_words[sizeof GUARD_ADDRESS_WORDS / sizeof *GUARD_ADDRESS_WORDS];
    for (size_t i = 0; i < sizeof guard_words / 4; i++) guard_words[i] = GUARD_ADDRESS_WORDS[i];
    memcpy(code, programs, size);
    place_code(code, ADDRESS_WORDS, sizeof ADDRESS_WORDS / 4, picture.va);
    for (int i = 0; i < 3; i++) {
        if (to[i] - from[i] > GUARD_ROOM) { free(code); return -1; }
        memcpy(guards + i * GUARD_ROOM, from[i], (size_t)(to[i] - from[i]));
        place_code((uint32_t *)(guards + i * GUARD_ROOM), guard_words, sizeof guard_words / 4, picture.va);
    }
    int bad = send(0, code, size, "programs") || send(OFF_GUARD, guards, sizeof guards, "picture guards") || send(OFF_MARK, zero, 0x1000, "marks") ||
              send(OFF_CONST, CONSTANTS, sizeof CONSTANTS, "constants") ||
              send(OFF_IMAGES + IMAGES[COUNTERS].offset, zero, IMAGES[COUNTERS].size, "counters") ||
              send_generator() || send_lists();
    uint32_t back[4];
    if (!bad) bad = peek(game, picture.va, back, 16) || memcmp(back, code, 16);
    free(code);
    return bad;
}
/* ---- the game's textures */
static int read_game(void *unused, uint64_t at, void *to, uint32_t n) { (void)unused; return peek(game, at, to, n); }
static int look(int near_only)
{
    static struct span map[4096];
    const double t = now();
    const int n = memory_map(game, map, 4096), found = n && find_textures(&search, &picture, map, n, near_only, read_game, NULL);
    if (!near_only) {
        say("search: %.0f MB in %.1f s; vectors %llx %ux%u (%u), depth %llx (%u) or %llx, HUD %llx (%u)", search.bytes / 1048576.0, now() - t,
            (unsigned long long)search.found[VECTORS].at, search.found[VECTORS].w, search.found[VECTORS].h, search.found[VECTORS].count,
            (unsigned long long)search.found[DEPTH].at, search.found[DEPTH].count, (unsigned long long)search.found[OTHER_DEPTH].at,
            (unsigned long long)search.found[HUD].at, search.found[HUD].count);
    }
    return found;
}
/* The places from the last game start: a second instead of seven. */
static void places_file(int write)
{
    char path[64];
    snprintf(path, sizeof path, DIR "/textures-%s-%d", picture.hdr ? "hdr" : "sdr", wish.percent);
    FILE *f = fopen(path, write ? "wb" : "rb");
    if (!f) return;
    if (write) fwrite(search.near, 8, search.near_n, f);
    else search.near_n = (uint32_t)fread(search.near, 8, 64, f);
    fclose(f);
}
/* Is the 3D scene there? 2 it moves, 1 it is there, 0 not, -1 cannot tell */
static int scene(const struct texture *t, uint32_t last[16][64])
{
    uint32_t b[64], filled = 0, moved = 0, n = 0;
    if (!t->at) return -1;
    for (int i = 0; i < 16; i++) {
        if (peek(game, t->at + (((uint64_t)t->w * t->h * 4 / 18 * (uint64_t)(i + 1)) & ~255ULL), b, sizeof b)) continue;
        for (int j = 0; j < 64; j++, n++) { filled += b[j] != 0; moved += b[j] != last[i][j]; }
        memcpy(last[i], b, sizeof b);
    }
    return !n ? -1 : filled * 5 < n ? 0 : moved * 50 >= n ? 2 : 1;
}
/* From the loading screen to the first moving picture. 1 = there */
static int game_loaded(void)
{
    static uint32_t last[2][16][64];
    double searched = -100, since = 0, told = now();
    int moving = 0, still = 0, blind = 0;
    places_file(0);
    if (search.near_n) look(1);
    for (;; nap(500)) {
        if (game_life(game) == GONE) return 0;
        if (refresh() || live.stop) { if (live.display_changed) return -1; continue; }
        if (!textures_final(&search) || !textures_fit(&search)) {
            moving = still = blind = 0;
            if (now() - searched >= 8) { look(0); searched = now(); }
            else if (search.near_n) look(1);
            if (textures_final(&search) && !textures_fit(&search) && now() - told > 60) {
                told = now();
                say("the game renders at %ux%u: another mod?", search.found[VECTORS].w, search.found[VECTORS].h);
                report(LOADING, "Another mod is in the way");
            }
            continue;
        }
        if (now() - since < .9) continue;
        since = now();
        const int a = scene(&search.found[DEPTH], last[0]), b = scene(&search.found[OTHER_DEPTH], last[1]), s = a > b ? a : b;
        moving = s == 2 ? moving + 1 : 0;
        still = s >= 1 ? still + 1 : 0;
        blind = s < 0 ? blind + 1 : 0;
        if (moving >= 2 || still >= 10 || blind >= 10) {
            say("the game has loaded (%s)", moving >= 2 ? "moving scene" : still >= 10 ? "still scene" : "by time");
            return 1;
        }
    }
}
/* New descriptors while frames are being added: stop adding, let the GPU finish, then replace. */
static void replace_lists(const char *why)
{
    const int on = live.on;
    say("lists again: %s", why);
    SET(on, 0);
    nap(150);
    if (send_lists()) { say("  failed; trying again"); nap(1000); if (send_lists()) { say("  failed; no added frames until the next search"); return; } }
    SET(on, on);
}
static const char *const NAMES[] = {"MihawkGen", "FSR 3.1", "LSFG 4"};
/* The other generator, while the game runs */
static void change_generator(void)
{
    const int on = live.on;
    SET(on, 0);
    nap(150);
    fsr = choose_generator();
    const int bad = send_generator() || send_lists();
    say("generator: %s%s", NAMES[fsr], bad ? ", failed" : "");
    if (bad) { memset(live.words, 0, sizeof live.words); poke(game, FIELD(words), live.words, sizeof live.words); } /* no lists: the game's frames alone */
    SET(on, on);
}
static void look_again(const char *why)
{
    static struct search before;
    before = search;
    if (!look(0) || !textures_final(&search) || !textures_fit(&search)) { search = before; return; }
    if (!same_textures(&before, &search)) replace_lists(why);
}
/* The GPU counts how much of each depth texture is in use; the one of the game's menu stays empty. */
static void watch_depth(double t)
{
    static int empty, frozen;
    static uint32_t last;
    static double searched = -100;
    uint32_t most[8] = {0}, c[8];
    for (int i = 0; i < 8; i++, nap(4))
        if (!peek(game, image_at(&picture, COUNTERS), c, sizeof c)) for (int j = 0; j < 8; j++) if (c[j] > most[j]) most[j] = c[j];
    const uint32_t all = (most[0] / 4) * (most[1] / 4);
    if (!all) return;
    if (most[4] > all / 5 && !search.live_depth) { search.live_depth = search.found[DEPTH].at; say("depth %llx is the scene's", (unsigned long long)search.live_depth); }
    empty = !search.live_depth && search.found[OTHER_DEPTH].at && most[4] < all / 100 && most[5] > all / 20 ? empty + 1 : 0;
    if (empty >= 2) {
        const struct texture other = search.found[OTHER_DEPTH];
        search.found[OTHER_DEPTH] = search.found[DEPTH];
        search.found[DEPTH] = other;
        empty = 0;
        replace_lists("the other depth has the scene");
    }
    frozen = most[4] == last && most[2] < all / 100 ? frozen + 1 : 0;
    last = most[4];
    if (frozen >= 6 && t - searched >= 30) { searched = t; frozen = 0; look_again("the game changed its textures"); }
}
/* ---- */
static int install(const struct display *d)
{
    static const uint8_t CALL[5] = {0xe8, 0xd0, 0x70, 0xa4, 0};
    static struct state s;
    uint8_t b[sizeof(struct state)], room[sizeof HOOKS];
    uint32_t record[10];
    memset(&s, 0, sizeof s);
    if (peek(game, FLIP_CALL, b, 5) || memcmp(b, CALL, 5)) return give_up("Another mod is in the way", "Another mod already uses the game's display");
    if (peek(game, STATE_AT, b, sizeof b) || peek(game, CODE_AT, room, sizeof room) || peek(game, RECORD, record, sizeof record)) return give_up("Restart the game", "The game's memory cannot be read");
    for (size_t i = 0; i < sizeof b; i++) if (b[i]) return give_up("Another mod is in the way", "Another mod uses the memory RKFG needs");
    for (size_t i = 0; i < sizeof room; i++) if (room[i]) return give_up("Another mod is in the way", "Another mod uses the memory RKFG needs");
    static const char *const KERNEL = "libkernel.sprx", *const VIDEO = "libSceVideoOut.sprx";
    s.fn_memsize = symbol(game, KERNEL, "sceKernelGetDirectMemorySize");
    s.fn_alloc = symbol(game, KERNEL, "sceKernelAllocateDirectMemory");
    s.fn_map = symbol(game, KERNEL, "sceKernelMapDirectMemory");
    s.fn_unmap = symbol(game, KERNEL, "sceKernelMunmap");
    s.fn_release = symbol(game, KERNEL, "sceKernelReleaseDirectMemory");
    s.fn_mmap = symbol(game, KERNEL, "mmap");
    s.fn_sleep = symbol(game, KERNEL, "sceKernelUsleep");
    s.fn_wait = symbol(game, "libSceAgcDriver.sprx", "sceAgcDriverWaitUntilSafeForRendering");
    s.fn_rate = symbol(game, VIDEO, "sceVideoOutSetFlipRate");
    s.fn_flipstatus = symbol(game, VIDEO, "sceVideoOutGetFlipStatus");
    s.fn_vblank = symbol(game, VIDEO, "sceVideoOutGetVblankStatus");
    s.fn_offers = symbol(game, VIDEO, "sceVideoOutIsOutputSupported"); /* these two only for 120 Hz */
    s.fn_output = symbol(game, VIDEO, "sceVideoOutConfigureOutput");
    s.fn_status = symbol(game, "libSceSystemService.sprx", "sceSystemServiceGetStatus"); /* may be missing: then no pause on the home screen */
    peek(game, FLIP_SLOT, &s.fn_flip, 8);
    if (!s.fn_memsize || !s.fn_alloc || !s.fn_map || !s.fn_unmap || !s.fn_release || !s.fn_mmap || !s.fn_sleep || !s.fn_wait || !s.fn_rate || !s.fn_flipstatus || !s.fn_flip)
        return give_up("Not supported on this console", "A system function is missing on this firmware");
    s.size = MEMORY;
    s.off_lists = OFF_LISTS;
    s.off_ui = OFF_UI;
    s.queue = wish.queue;
    s.shortcut = SHORTCUT;
    s.extra_buffer = (int32_t)record[1];
    s.extra_buffer2 = (int32_t)record[1] + 1;
    s.frames = 1;
    s.number = 3;
    s.buffer0 = d->buffer[0];
    s.buffer1 = d->buffer[1];
    s.reset = d->reset;
    s.format_seen = d->format;
    picture.game[0] = d->buffer[0];
    picture.game[1] = d->buffer[1];
    memcpy(&picture.extra, record + 2, 8);
    picture.extra2 = record[9] & 2 ? picture.extra + 0x2000000 : 0; /* they lie one after the other */
    picture.hdr = d->format == 24;
    /* The game delivers a frame every 33.3 ms; a patch that lifts its limit would only make it stutter. */
    const uint64_t a = __builtin_ia32_rdtsc();
    const double t = now();
    nap(200);
    millisecond = (uint64_t)((double)(__builtin_ia32_rdtsc() - a) / (now() - t) / 1000);
    s.min_ticks = millisecond * 65 / 2;
    s.magic = STATE_MAGIC;
    if (!executable(game, CODE_AT, sizeof HOOKS)) { nap(500); if (!executable(game, CODE_AT, sizeof HOOKS)) return give_up("Restart the game", "The game's memory cannot be changed"); }
    if (poke(game, STATE_AT, &s, sizeof s) || patch(game, CODE_AT, HOOKS, sizeof HOOKS)) return give_up("Restart the game", "The game's memory cannot be changed");
    const int32_t away = (int32_t)((int64_t)CODE_AT - (int64_t)(FLIP_CALL + 5));
    uint8_t call[5] = {0xe8};
    memcpy(call + 1, &away, 4);
    const uint64_t pad = CODE_AT + HOOK_PAD, rate = CODE_AT + HOOK_RATE;
    uint64_t was = 0;
    live = s;
    if (!peek(game, PAD_SLOT, &was, 8) && was) { SET(fn_pad, was); if (patch(game, PAD_SLOT, &pad, 8)) say("no controller shortcut"); }
    if (!peek(game, RATE_SLOT, &was, 8) && was == s.fn_rate) { SET(fn_game_rate, was); if (!patch(game, RATE_SLOT, &rate, 8)) SET(rate_hooked, 1); }
    if (patch(game, FLIP_CALL, call, 5)) return give_up("Restart the game", "The game's memory cannot be changed");
    say("hooks in; output %s, added frames go to display buffer %d", picture.hdr ? "HDR" : "SDR", s.extra_buffer);
    /* The first flip takes the memory. The game may still hold it for a moment while it loads. */
    for (int tries = 1;; tries++) {
        for (int i = 0; i < 100; i++) { nap(100); if (refresh() || game_life(game) == GONE) { if (game_life(game) == GONE) return 0; continue; } if (live.stage == ST_LOADING || live.stage < 0) break; }
        if (live.stage == ST_LOADING) break;
        say("memory: stage %d, allocation %x, mapping %x", live.stage, (unsigned)live.rc_alloc, (unsigned)live.rc_map);
        if (live.stage != ST_NO_MEMORY && live.stage != ST_NO_MAP) return give_up("Restart the game", "The game did not take the frame generation data");
        if (tries == 40) return give_up("Restart the game", "Not enough free memory in the game. Restart the game");
        nap(2000);
        SET(stage, ST_NEW);
    }
    picture.va = live.va;
    say("memory: %u MB at %llx", (unsigned)(MEMORY >> 20), (unsigned long long)live.va);
    return 1;
}
/* The vectors cannot be relied on in HDR. */
static uint32_t fixes(void) { return picture.hdr ? 0x40000000u | 49u : (uint32_t)wish.fixes; }
static void switches(void)
{
    uint32_t ui[16] = {0};
    ui[3] = (uint32_t)picture.hdr;
    ui[12] = fixes();
    memcpy(live.ui, ui, sizeof ui);
    poke(game, FIELD(ui), ui, sizeof ui);
}
/* Aiming at 40 FPS while the game makes 30 leaves its frames up for three or four refreshes in turn. Then a steady 30 looks
 * better; now and then it is tried again. 1 = steady */
static int steady(double t, double real)
{
    static double since, until, last, wait = 30;
    if (t - last > 3) since = 0; /* it was not asked for a while */
    last = t;
    if (t < until) return 1;
    if (until && !since) since = t; /* a new try */
    if (real >= 32) { since = until = 0; wait = 30; return 0; }
    if (real < 1) { since = 0; return 0; }
    if (!since) since = t;
    if (t - since < 6) return 0;
    until = t + wait;
    wait = wait < 240 ? wait * 2 : 240;
    since = 0;
    say("%.1f FPS: a steady 30 with two added frames for %.0f s", real, until - t);
    return 1;
}
/* GTA VI knows three goals; what is asked for goes to the nearest */
static int goal(void) { return wish.target < 75 ? 60 : wish.target < 105 ? 90 : 120; }
/* One or two added frames. Two need the output at 120 Hz and a game that keeps up; asked once a second. */
static void choose_frames(double t, double real, double hz)
{
    static double asked, slow_since, again;
    const int want = goal() > 60 && picture.extra2 && live.fn_offers && live.fn_output;
    if (want && !live.ask) { asked = t; SET(ask, 1); return; }
    if (live.ask == 2 && !live.fast && asked && t - asked >= 3) {
        const int fast = hz > 100 && hz < 140;
        if (fast) { SET(fast, 1); say("output at %.0f Hz", hz); }
        else if (t - asked > 12) { say("no 120 Hz: offered %d, answer %x, %.0f Hz", live.offered, (unsigned)live.rc_output, hz); asked = 0; }
    }
    int frames = want && live.fast && t >= again ? 2 : 1;
    if (live.frames == 2 && frames == 2) { /* below this, one added frame looks better */
        if (real >= 26 || real < 1) slow_since = 0; else if (!slow_since) slow_since = t; else if (t - slow_since > 5) { slow_since = 0; again = t + 60; frames = 1; say("%.1f FPS: one added frame for a minute", real); }
    }
    const int forty = frames == 2 && lifted && goal() == 120 && !steady(t, real), four = frames == 2 && !forty;
    if (four != live.four) SET(four, four);
    const uint64_t floor = forty ? millisecond * 123 / 5 : millisecond * 65 / 2; /* 40 or 30 FPS */
    if (floor != live.min_ticks) SET(min_ticks, floor);
    if (frames != live.frames) { SET(frames, frames); switches(); say("%d added frame%s", frames, frames == 2 ? "s" : ""); }
}
static void run(int percent)
{
    int user = 1, wished = 1, resting = 0, home = 0, warned = 0, high = 0;
    uint32_t last_fixes = fixes();
    double pressed = 0, second = now(), rest_since = 0, away = 0;
    const double begin = second;
    uint64_t calls = live.calls, added = live.added;
    uint32_t refreshes = live.vblanks;
    int latched = 0, rescans = 0;
    for (long n = 0;; n++, nap(10)) {
        const double t = now();
        const enum life life = n % 10 == 0 ? game_life(game) : ALIVE;
        if (life == GONE) return;
        if (life == STOPPED) { for (; game_life(game) == STOPPED; nap(1000)) {} second = now(); refresh(); calls = live.calls; added = live.added; refreshes = live.vblanks; continue; }
        if (n % 2 == 0) {
            const int awake = console_awake();
            if (!awake && !resting) { resting = 1; rest_since = t; SET(rest, 1); }
            if (resting && !awake && t - rest_since > 3) { false_alarm(); if (console_awake()) { resting = 0; SET(rest, 0); } }
            else if (awake && resting) { resting = 0; SET(rest, 0); say("awake again"); }
            if (resting) continue;
        }
        uint32_t buttons = 0;
        if (n % 4 == 0 && !peek(game, FIELD(pad_now), &buttons, 4)) {
            if ((buttons & SHORTCUT) != SHORTCUT) { pressed = 0; latched = 0; }
            else if (!pressed) pressed = t;
            else if (!latched && t - pressed >= .4) { latched = 1; user = !user; say("controller: %s", user ? "on" : "off"); }
        }
        if (wish.on && !wished) user = 1; /* switched on in RKFG after an off on the controller */
        wished = wish.on;
        const int on = wish.on && user;
        if (wish.fsr != asked) change_generator();
        if (on != live.on) SET(on, on);
        if (fixes() != last_fixes) { last_fixes = fixes(); switches(); say("picture fixes %x", last_fixes); }
        const int queue = wish.queue + (live.frames == 2) + (live.four != 0);
        if (queue != live.queue) { SET(queue, queue); say("queue %d", live.queue); }
        if (t - second < 1) continue;
        if (refresh()) continue;
        if (live.stop) {
            give_up("Restart the game", live.display_changed ? "the display mode changed" : "ended from the game");
            while (game_life(game) != GONE) nap(500);
            return;
        }
        const double took = t - second, real = (double)(live.calls - calls) / took, more = (double)(live.added - added) / took, hz = (uint32_t)(live.vblanks - refreshes) / took;
        second = t; calls = live.calls; added = live.added; refreshes = live.vblanks;
        if (live.system & 2) away = t;
        home = away && t - away < 1.5;
        rates((unsigned)(real * 10 + .5), (unsigned)(more * 10 + .5), user);
        report(home ? HOME : on ? RUNNING : PAUSED, NULL);
        high = hz > 100 && hz < 140 && !live.ask ? high + 1 : 0;
        if (high >= 5 && !warned) { warned = 1; say("output at %.0f Hz", hz); }
        const int age = (int)(t - begin);
        if (age % 60 == 10) say("%.1f + %.1f FPS, %.0f Hz; held %u, no room %llu, bad list %llu, bad buffer %llu, no wait %llu, grown %u, 30 Hz asked %u", real, more, hz,
                                live.waits, (unsigned long long)live.no_room, (unsigned long long)live.bad_list, (unsigned long long)live.bad_index, (unsigned long long)live.no_wait, live.grown, live.rate_held);
        if (real < 1 || home) continue; /* it is not drawing: leave it alone */
        if (age >= 5) choose_frames(t, on ? real : 0, hz);
        if (age % 5 == 3) keep_picture(game, percent);
        if ((rescans == 0 && age >= 30) || (rescans == 1 && age >= 120)) { rescans++; look_again("newer textures"); }
        if (on) watch_depth(t);
    }
}
static void session(void)
{
    const int percent = wish.percent;
    int r = NOT_YET;
    report(STARTING, NULL);
    for (int i = 0; r == NOT_YET && i < 10000; i++) {
        if (i && game_life(game) == GONE) return;
        r = hold(game, 1) ? prepare(game) : NOT_YET;
        if (r == PREPARED) { prepare_picture(game, percent); if (goal() == 120) lifted = lift_limit(game); }
        hold(game, 0);
        if (r == NOT_YET) nap(1);
    }
    say("preparation: %d", r);
    if (r == TOO_LATE) report(LATE, NULL);
    else if (r != PREPARED)
        give_up(r == OTHER_VERSION ? "Needs game version 01.002.001" : r == OCCUPIED ? "Another mod is in the way" : "Restart the game", "not prepared");
    else {
        struct display d;
        const int ready = display_ready(&d);
        if (ready < 0) give_up("Restart the game", "The game's display did not start as expected. Restart the game");
        else if (ready && (report(LOADING, NULL), install(&d))) {
            const int loaded = game_loaded();
            if (loaded < 0) give_up("Restart the game", "The display mode changed. Restart the game");
            else if (loaded) {
                if (send_all()) give_up("Restart the game", "The game did not take the frame generation data. Restart the game");
                else {
                    places_file(1);
                    switches();
                    SET(on, wish.on);
                    SET(stage, ST_RUNNING);
                    say("running, %s", NAMES[fsr]);
                    run(percent);
                }
            }
        }
    }
    while (game_life(game) != GONE) nap(200);
}
static int another_engine(void)
{
    int pid = 0, phase = 0;
    long t = 0;
    FILE *f = fopen(DIR "/state", "r");
    if (!f) return 0;
    const int n = fscanf(f, "%d %ld %d", &pid, &t, &phase);
    fclose(f);
    return n == 3 && phase != CLOSED && pid > 0 && pid != getpid() && !kill(pid, 0) && labs((long)time(NULL) - t) < 6;
}
int main(void)
{
    mkdir(DIR, 0777);
    if (another_engine()) return 0;
    signal(SIGPIPE, SIG_IGN);
    say("---- engine " ENGINE_ID ", waiting for the game");
    start_reports();
    if (find_game() <= 0) allow_120(wish.force);
    const double from = now();
    for (long n = 0; wish.on && wish.current; n++) { /* the game must be caught within its first second */
        if (n % 32 == 0 && !console_awake()) { nap(250); continue; }
        if ((game = find_game()) > 0) break;
        if (n % 64 == 1) allow_120(wish.force);
        nap(now() - from < 30 ? 1 : 2);
    }
    if (game > 0) {
        const double t = now();
        say("the game is process %d", (int)game);
        if (!strcmp(game_title, "PPSA38500")) session();
        else any_session(game);
        say("the game closed after %.0f s", now() - t);
    }
    report(CLOSED, NULL);
    end_reports();
    return 0;
}
