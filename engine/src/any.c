/* A game RKFG knows nothing of: a few functions it imports are replaced before it sets up its display, and LSFG 4, which needs
 * finished pictures only, makes the added frames. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include "any.h"
#include "lsfg.h"
#include "fsr.h"
#include "neural.h"
#include "../data/fsr.h"
#include "any_code.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define ROOM (((sizeof ANY_CODE + 15) & ~15u) + sizeof(struct any))
#define FIELD(f) (page + offsetof(struct any, f))
#define SET(f, ...) do { live.f = __VA_ARGS__; poke(game, FIELD(f), &live.f, sizeof live.f); } while (0)
enum { PROGRAMS_MOST = 0x18000 };
extern const uint8_t fsr_programs[], fsr_programs_end[], programs[], programs_end[], weights[], weights_end[];
static pid_t game;
static uint64_t page, millisecond;
static struct any live;
static struct picture picture;
static uint32_t copies, file_bytes;
static uint8_t zero[ANY_PIECE];
static int refresh(void) { return peek(game, page, &live, sizeof live); }
static void fail(const char *why, const char *more) { say("%s", more); report(FAILED, why); }

static int send(uint64_t offset, const void *from, uint32_t n)
{
    for (uint32_t done = 0; done < n;) {
        const uint32_t part = n - done < ANY_PIECE ? n - done : ANY_PIECE;
        const uint64_t place[2] = {offset + done, (part + 7) & ~7ULL};
        copies++;
        if (poke(game, live.staging, (const uint8_t *)from + done, part) || poke(game, FIELD(copy_offset), place, 16) || poke(game, FIELD(copy_seq), &copies, 4)) return -1;
        uint32_t seen = copies - 1;
        for (const double t = now(); seen != copies && now() - t < 5;) { nap(2); if (peek(game, FIELD(copy_done), &seen, 4)) break; }
        if (seen != copies) { say("the game drew nothing for 5 s"); return -1; }
        done += part;
    }
    return 0;
}
/* ---- the game's imports. Its own libraries may make the display calls, and may be loaded late. */
enum { MEMSIZE, REGISTER, DCB_FLIP, CPU_FLIP, SUBMIT, RATE, OUTPUT, ALLOCATE, ALLOCATE_MAIN, AVAILABLE, STATUS, STATUS_VRR, SIZE, HOOKED, NAMES_N = HOOKED + 7 };
static const struct { const char *lib, *name, id[12]; int hook; uint32_t field; } IMPORTS[HOOKED] = {
    {"libkernel.sprx", "sceKernelGetDirectMemorySize", "pO96TwzOm5E", ANY_MEMSIZE, offsetof(struct any, fn_memsize)},
    {"libSceVideoOut.sprx", "sceVideoOutRegisterBuffers2", "rKBUtgRrtbk", ANY_REGISTER, offsetof(struct any, fn_register)},
    {"libSceAgc.sprx", "sceAgcDcbSetFlip", "YUeqkyT7mEQ", ANY_DCB, offsetof(struct any, fn_dcb_flip)},
    {"libSceVideoOut.sprx", "sceVideoOutSubmitFlip", "U46NwOiJpys", ANY_CPU, offsetof(struct any, fn_cpu_flip)},
    {"libSceAgcDriver.sprx", "sceAgcDriverSubmitDcb", "UglJIZjGssM", ANY_SUBMIT, offsetof(struct any, fn_submit)},
    {"libSceVideoOut.sprx", "sceVideoOutSetFlipRate", "CBiu4mCE1DA", ANY_RATE, offsetof(struct any, fn_rate)},
    {"libSceVideoOut.sprx", "sceVideoOutConfigureOutput", "w0hLuNarQxY", ANY_OUTPUT, offsetof(struct any, fn_output)},
    {"libkernel.sprx", "sceKernelAllocateDirectMemory", "rTXw65xmLIA", ANY_ALLOCATE, offsetof(struct any, fn_allocate)},
    {"libkernel.sprx", "sceKernelAllocateMainDirectMemory", "B+vc2AO2Zrc", ANY_ALLOCATE_MAIN, offsetof(struct any, fn_allocate_main)},
    {"libkernel.sprx", "sceKernelAvailableDirectMemorySize", "C0f7TJcbfac", ANY_AVAILABLE, offsetof(struct any, fn_available)},
    {"libSceVideoOut.sprx", "sceVideoOutGetOutputStatus", "utPrVdxio-8", ANY_STATUS, offsetof(struct any, fn_state)},
    {"libSceVideoOut.sprx", "sceVideoOutGetOutputStatusWithVrr", "gWT7X8H0bYs", ANY_STATUS_VRR, offsetof(struct any, fn_state_vrr)},
    {"libSceVideoOut.sprx", "sceVideoOutGetResolutionStatus", "6kPnj51T62Y", ANY_SIZE, offsetof(struct any, fn_size)}};
/* other ways to the display, only for the log */
static const char OTHERS[NAMES_N - HOOKED][2][12] = {{"ebixW91gpPw", "ACB flip"}, {"OyhLgYOdHDE", "flip 2"}, {"+JL9Z68DSLc", "AGC flip"}, {"6UzEidRZwkg", "many DCBs"}, {"HF3YllT3mXU", "many ACBs"}, {"w3BY+tAEiQY", "old buffers"}, {"xbxNatawohc", "GNM flip"}};
static struct slot { uint64_t at; uint8_t which, in; } slots[96];
static int slots_n, known_n;
static uint64_t known[256], code, address[HOOKED];
static int name_of(const char *id)
{
    if (id[11] != '#' && id[11]) return -1;
    for (int k = 0; k < HOOKED; k++) if (!memcmp(id, IMPORTS[k].id, 11)) return k;
    for (int k = HOOKED; k < NAMES_N; k++) if (!memcmp(id, OTHERS[k - HOOKED][0], 11)) return k;
    return -1;
}
static void *table(uint64_t at, uint64_t n) { void *p = at && n && n < 0x4000000 ? malloc(n + 16) : 0; if (p) memset((char *)p + n, 0, 16); if (p && kernel_read(at, p, n)) { free(p); p = 0; } return p; }
/* Where the import with this offset lies. Firmware and programs count it from different places; the right one holds the function, or a
 * way into the program itself while it is not looked up yet. */
static uint64_t place(const struct module_info *m, uint64_t offset, int which)
{
    const uint64_t from[4] = {m->base - m->virtual_base, m->base, m->data, 0};
    uint64_t maybe = 0;
    for (int i = 0; i < 4; i++) {
        const uint64_t at = from[i] + offset;
        uint64_t v = 0;
        if (at & 7 || at < m->base || at + 8 > m->base + m->size || peek(game, at, &v, 8)) continue;
        if (which < HOOKED && v && v == address[which]) return at;
        if (!maybe && v > m->base && v < m->base + m->size) maybe = at;
    }
    return maybe;
}
/* 1 = every import was found */
static int read_module(const struct module_info *m, int last)
{
    struct symbol { uint32_t name; uint8_t info, other; uint16_t part; uint64_t value, size; } *symbols = table(m->symbols, m->symbols_size);
    struct jump { uint64_t offset, info; int64_t add; } *jumps;
    char *names = table(m->names, m->names_size);
    int here[NAMES_N] = {0}, lost = 0;
    for (int t = 0; symbols && names && t < 2; t++) {
        if (!(jumps = table(m->jumps[t], m->jumps_size[t]))) continue;
        for (uint64_t i = 0; i < m->jumps_size[t] / sizeof *jumps; i++) {
            const uint32_t s = (uint32_t)(jumps[i].info >> 32), type = (uint32_t)jumps[i].info;
            if (!s || s >= m->symbols_size / sizeof *symbols || (type != 7 && type != 6 && type != 1) || symbols[s].name + 12ull > m->names_size) continue;
            const int k = name_of(names + symbols[s].name);
            if (k < 0) continue;
            here[k]++;
            if (k >= HOOKED) continue;
            const uint64_t at = place(m, jumps[i].offset, k);
            int have = !at || slots_n == 96;
            for (int j = 0; j < slots_n && !have; j++) have = slots[j].at == at;
            if (!have) slots[slots_n++] = (struct slot){at, (uint8_t)k, 0};
            lost += !at;
            if (!at && last) say("  import %s at offset %llx not found", IMPORTS[k].name, (unsigned long long)jumps[i].offset);
        }
        free(jumps);
    }
    const char *name = strrchr(m->path, '/');
    char line[256] = "";
    for (int k = 0; k < NAMES_N; k++) if (here[k]) snprintf(line + strlen(line), sizeof line - strlen(line), " %s %d,", k < HOOKED ? IMPORTS[k].name : OTHERS[k - HOOKED][1], here[k]);
    if ((*line && !lost) || last) say("%s at %llx, %llu MB (text %llx, data %llx + %llx, counted from %llx, room %d):%s%s", name ? name + 1 : m->path, (unsigned long long)m->base, (unsigned long long)(m->size >> 20), (unsigned long long)m->text,
        (unsigned long long)m->data, (unsigned long long)m->data_size, (unsigned long long)m->virtual_base, m->room != 0, line, symbols && names ? "" : " no tables");
    const int done = symbols && names && !lost;
    free(symbols);
    free(names);
    return done;
}
/* only what is surely the game's own is ever touched */
static int of_system(const struct module_info *m) { return !m->path[0] || strstr(m->path, "/common/") || strstr(m->path, "/system") || strstr(m->path, "/priv/"); }
/* ---- the game's memory. Ours is taken before the game's, and the game is told of less: one that divides what there is then leaves it
 * alone. But some have a pool whose size is fixed in their code, and it may be asked for last, when too little is left. A program with such
 * sizes in its code is only looked at during its first run. What is known is kept for each game:
 *   FIRST  ours is taken first
 *   LESS   so it is, and the pool's size is made smaller in the code before it is used
 *   LOOK   nothing is taken; the next start will know more */
enum { UNKNOWN, FIRST, LESS, LOOK, PLACES = 32 };
#define CUT 0xC000000ull /* five pictures and the block, in steps every pool can have */
static struct { int how, good /* it had a picture that way */, fails[2] /* starts that ended before, for FIRST and LESS */, n; uint64_t pool; uint32_t at[PLACES]; } plan;
static uint64_t program[2];
static void plan_file(int keep)
{
    char path[96];
    snprintf(path, sizeof path, DIR "/engine.memory-%s", game_title);
    FILE *f = fopen(path, keep ? "w" : "r");
    if (!keep) memset(&plan, 0, sizeof plan);
    if (!f) return;
    unsigned long long pool = plan.pool;
    if (keep) {
        fprintf(f, "memory %d %d %d %d %llx %d", plan.how, plan.good, plan.fails[0], plan.fails[1], pool, plan.n);
        for (int i = 0; i < plan.n; i++) fprintf(f, " %x", plan.at[i]);
    } else {
        int ok = fscanf(f, "memory %d %d %d %d %llx %d", &plan.how, &plan.good, &plan.fails[0], &plan.fails[1], &pool, &plan.n) == 6 && plan.n >= 0 && plan.n <= PLACES;
        for (int i = 0; ok && i < plan.n; i++) ok = fscanf(f, "%x", &plan.at[i]) == 1;
        plan.pool = pool;
        if (!ok) memset(&plan, 0, sizeof plan);
    }
    fclose(f);
}
/* Goes through the program in pieces; each place where an instruction loads a number of 64 bits, or, when looking for one, where it lies as data */
/* How many pieces could not be read, or not in time */
static double until;
static int numbers(uint64_t wanted, void (*found)(uint32_t at, uint64_t v))
{
    int lost = 0;
    enum { PIECE = 0x10000 };
    static uint8_t b[PIECE + 16];
    for (uint64_t at = program[0]; at + 16 < program[1]; at += PIECE) {
        const size_t n = program[1] - at < sizeof b ? program[1] - at : sizeof b;
        if ((until && now() > until) || peek(game, at, b, n)) { lost++; continue; }
        for (size_t i = 0; i + 10 <= n && i < PIECE; i++) {
            uint64_t v;
            if ((b[i] & 0xfe) == 0x48 && (b[i + 1] & 0xf8) == 0xb8) { /* mov r64, number */
                memcpy(&v, b + i + 2, 8);
                if (!wanted || v == wanted) found((uint32_t)(at + i + 2 - program[0]), v);
            } else if (wanted && !((at + i) & 7)) {
                memcpy(&v, b + i, 8);
                if (v == wanted && (i < 2 || (b[i - 2] & 0xfe) != 0x48 || (b[i - 1] & 0xf8) != 0xb8)) found((uint32_t)(at + i - program[0]), v);
            }
        }
    }
    return lost;
}
static struct { uint64_t size; int n; } sizes[24];
static int sizes_n;
static void size_found(uint32_t at, uint64_t v)
{
    (void)at;
    if (v <= 0x100000000ull || v >= 0x340000000ull || v & 0xffff || !(v & (v - 1))) return; /* more than 4 GB, less than 13; a single bit is a flag */
    int k = 0;
    while (k < sizes_n && sizes[k].size != v) k++;
    if (k == (int)(sizeof sizes / sizeof *sizes)) return;
    if (k == sizes_n) sizes[sizes_n++].size = v;
    sizes[k].n++;
}
static void place_found(uint32_t at, uint64_t v) { (void)v; if (plan.n < PLACES) plan.at[plan.n] = at; plan.n++; }
static int find_sizes(void)
{
    const double from = now();
    sizes_n = 0;
    memset(sizes, 0, sizeof sizes);
    const int lost = numbers(0, size_found);
    say("looked for sizes in %llu MB of code: %d found in %.2f s, %d pieces could not be read", (unsigned long long)((program[1] - program[0]) >> 20), sizes_n, now() - from, lost);
    for (int k = 0; k < sizes_n; k++) say("  %llu MB (%llx) at %d places", (unsigned long long)(sizes[k].size >> 20), (unsigned long long)sizes[k].size, sizes[k].n);
    return lost;
}
/* The size that makes up, with what the game asked for through the calls we see and what is left, all the memory there was. 1 = found */
static int fixed_pool(void)
{
    const uint64_t rest = live.game_bytes + live.largest, all = live.all;
    uint64_t best = 0, off = all / 50;
    find_sizes();
    for (int k = 0; k < sizes_n; k++) {
        const uint64_t sum = sizes[k].size + rest, by = sum > all ? sum - all : all - sum;
        if (by < off) { off = by; best = sizes[k].size; }
    }
    if (!best) return 0;
    plan.pool = best;
    plan.n = 0;
    numbers(best, place_found);
    say("the pool: %llu MB, %d places", (unsigned long long)(best >> 20), plan.n);
    if (plan.n <= PLACES) return 1;
    plan.n = 0;
    return 0;
}
/* After a run in which nothing was taken: 1 = there will be room at the next start */
static int learn(void)
{
    if (!live.look) return 0;
    const uint64_t all = live.all, asked = live.game_bytes;
    say("there were %llu MB; the game asked for %llu through the calls we see, and %llu are left in one piece", (unsigned long long)(all >> 20), (unsigned long long)(asked >> 20), (unsigned long long)(live.largest >> 20));
    const int how = all && asked < all / 100 * 85 && fixed_pool() ? LESS : FIRST;
    if (plan.fails[how - 1] >= 2) { say("that did not work twice"); return 0; }
    say("the next time: %s", how == LESS ? "a smaller pool for the game" : "ours first");
    plan.how = how;
    plan.good = 0;
    plan_file(1);
    return 1;
}
/* 1 = done, 0 later, -1 = not this time */
static int smaller_pool(void)
{
    const uint64_t less = plan.pool - CUT;
    uint64_t v;
    int done = 0, other = 0;
    static int tries;
    for (int i = 0; i < plan.n; i++) {
        if (peek(game, program[0] + plan.at[i], &v, 8) || !v) return ++tries < 500 ? 0 : -1;
        other += v != plan.pool;
    }
    if (other) { say("the game is another version"); memset(&plan, 0, sizeof plan); return -1; }
    while (done < plan.n && !patch(game, program[0] + plan.at[done], &less, 8)) done++;
    if (done == plan.n) return 1;
    while (done > 0) patch(game, program[0] + plan.at[--done], &plan.pool, 8);
    return -1;
}
/* The hooks go into the program as soon as the system's kernel library is there: what they do for the display comes later, the
 * game's memory is given out in its first moments. 1 = in, 0 later, -1 no */
static int put_code(const struct module_info *m)
{
    static struct any s;
    static const char *const KERNEL = "libkernel.sprx";
    static const struct { const char *name; uint32_t field; } NEEDED[] = {{"sceKernelAllocateDirectMemory", offsetof(struct any, fn_alloc)}, {"sceKernelMapDirectMemory", offsetof(struct any, fn_map)},
        {"sceKernelReleaseDirectMemory", offsetof(struct any, fn_release)}, {"mmap", offsetof(struct any, fn_mmap)}, {"sceKernelUsleep", offsetof(struct any, fn_sleep)}, {"sceKernelMunmap", offsetof(struct any, fn_unmap)}};
    if (!address[MEMSIZE]) return 0;
    for (size_t i = 0; i < sizeof NEEDED / sizeof *NEEDED; i++) {
        uint64_t v = symbol(game, KERNEL, NEEDED[i].name);
        if (!v) return 0;
        memcpy((char *)&s + NEEDED[i].field, &v, 8);
    }
    s.fn_flexible = symbol(game, KERNEL, "sceKernelMapFlexibleMemory");
    s.fn_flexible_left = symbol(game, KERNEL, "sceKernelAvailableFlexibleMemorySize");
    code = of_system(m) ? 0 : code_room(game, m, ROOM);
    if (!code) { fail("Not supported in this game", "no room for the hooks"); return -1; }
    program[0] = m->base;
    program[1] = m->virtual_base > m->base && m->virtual_base < m->base + m->size ? m->virtual_base : m->base + m->size;
    /* Its code is changed, and looked through, only in a game that has just begun: its display library is not there yet */
    const int begun = !address[REGISTER];
    int cut = -1, look = plan.how == LOOK;
    if (plan.how == LESS) { if (begun && !(cut = smaller_pool())) return 0; look = cut < 0; }
    if (plan.how == UNKNOWN) {
        look = !begun;
        until = now() + 2.5; /* the game stands still meanwhile */
        if (begun) { plan.how = (uint64_t)find_sizes() > (program[1] - program[0]) >> 19 || sizes_n ? LOOK : FIRST; look = plan.how == LOOK; plan_file(1); }
        until = 0;
    }
    for (int k = 0; k < HOOKED; k++) memcpy((char *)&s + IMPORTS[k].field, &address[k], 8);
    s.magic = ANY_MAGIC;
    s.now = s.last = -1;
    s.gap = 1;
    s.queue = 2;
    s.length = 2 << 16;
    s.each = 2;
    s.as_small = !wish.percent ? 0 : wish.percent <= 25 ? 540 : wish.percent <= 33 ? 720 : wish.percent <= 42 ? 900 : 1080;
    s.pictures_wanted = s.as_small ? 5 : 4; /* room for 4x in any mode; one more for the large copy of a small picture */
    s.lists_for = ~0u;
    s.look = look;
    if (look) s.as_small = 0; /* nothing could make it large */
    static uint8_t blob[sizeof ANY_CODE];
    memcpy(blob, ANY_CODE, sizeof blob);
    page = code + ((sizeof blob + 15) & ~15u);
    int marks = 0;
    for (size_t k = 0; k + 8 <= sizeof blob; k++) {
        uint64_t v;
        memcpy(&v, blob + k, 8);
        if (v - ANY_MARK < sizeof(struct any)) { v += page - ANY_MARK; memcpy(blob + k, &v, 8); marks++; k += 7; }
    }
    if (marks != ANY_MARKS || poke(game, page, &s, sizeof s) || patch(game, code, blob, sizeof blob)) { fail("Restart the game", "the hooks were not written"); return -1; }
    live = s;
    say("hooks at %llx; memory: %s", (unsigned long long)code, look ? "only looked at this time" : cut > 0 ? "a smaller pool for the game" : "ours first");
    return 1;
}
static int remember(int add)
{
    char path[96];
    snprintf(path, sizeof path, DIR "/engine.60-%s", game_title); /* this game was seen doing 60 */
    FILE *f = fopen(path, add ? "w" : "r");
    if (f) fclose(f);
    return f != NULL;
}
/* What the display hooks need. 1 = all there */
static int display_ready(void)
{
    static const struct { const char *lib, *name; uint32_t field; int must; } LATE_ONES[] = {
        {"libSceAgcDriver.sprx", "sceAgcDriverWaitUntilSafeForRendering", offsetof(struct any, fn_wait), 1}, {"libSceVideoOut.sprx", "sceVideoOutGetFlipStatus", offsetof(struct any, fn_pending), 1},
        {"libSceVideoOut.sprx", "sceVideoOutGetVblankStatus", offsetof(struct any, fn_vblank), 0}, {"libSceVideoOut.sprx", "sceVideoOutIsOutputSupported", offsetof(struct any, fn_offers), 0},
        {"libSceVideoOut.sprx", "sceVideoOutConfigureOutput", offsetof(struct any, fn_output), 0}, {"libSceSystemService.sprx", "sceSystemServiceGetStatus", offsetof(struct any, fn_status), 0}};
    static int done;
    if (done) return 1;
    if (!address[REGISTER] || !address[RATE] || (!address[DCB_FLIP] && !address[CPU_FLIP])) return 0;
    uint64_t v[sizeof LATE_ONES / sizeof *LATE_ONES];
    for (size_t i = 0; i < sizeof v / 8; i++) if (!(v[i] = symbol(game, LATE_ONES[i].lib, LATE_ONES[i].name)) && LATE_ONES[i].must) return 0;
    for (size_t i = 0; i < sizeof v / 8; i++) poke(game, page + LATE_ONES[i].field, &v[i], 8);
    /* a game that was seen doing 60 gets its 120 Hz with its buffers; the others only when it is known what they do at 60 */
    const int32_t force = v[3] && v[4] && remember(0);
    poke(game, FIELD(force), &force, 4);
    say("display hooks; Force 120 Hz %s; %s", wish.force ? "on" : "off", !v[3] || !v[4] ? "the calls for the output are missing" : force ? "120 Hz from the start" : "60 Hz first");
    return done = 1;
}
/* Looks for libraries that came, and puts the hooks where the functions are called. Call with the game held. -1 = it cannot be */
static int step(void)
{
    static struct module_info m[256];
    const int n = modules(game, m, 256);
    const struct module_info *program = 0;
    for (int i = 0; i < n; i++) if (m[i].base == GAME) program = &m[i];
    if (!program) return 0; /* the system is still loading it */
    for (int k = 0; k < HOOKED; k++)
        if (!address[k] && (address[k] = symbol(game, IMPORTS[k].lib, IMPORTS[k].name)) && page) poke(game, page + IMPORTS[k].field, &address[k], 8);
    if (!page) { const int r = put_code(program); if (r <= 0) return r; }
    const int display = display_ready();
    static uint8_t tries_of[256];
    for (int i = 0; i < n; i++) {
        int old = of_system(&m[i]) || !m[i].base;
        for (int k = 0; !old && k < known_n; k++) old = known[k] == m[i].base;
        if (old || known_n == 256) continue;
        /* a module whose imports are not filled in yet is looked at again */
        if (tries_of[i] % 8 == 0 && (read_module(&m[i], tries_of[i] >= 200) || tries_of[i] >= 200)) known[known_n++] = m[i].base;
        tries_of[i]++;
    }
    for (int i = 0; i < slots_n; i++) { /* also again, where the system has put its own back */
        const uint64_t to = code + (uint64_t)IMPORTS[slots[i].which].hook;
        uint64_t v;
        if (!address[slots[i].which] || (!display && slots[i].which != MEMSIZE && slots[i].which < ALLOCATE) || peek(game, slots[i].at, &v, 8) || v == to) continue;
        if (patch(game, slots[i].at, &to, 8)) { fail("Restart the game", "the game's imports cannot be changed"); return -1; }
        slots[i].in++;
    }
    return 0;
}
/* ---- the display */
/* Everything for the display as it is now. 1 = done, 0 = later, -1 = not in this game */
static int made_with = -1; /* the generator in place: 0 MihawkGen, 1 FSR 3.1, 2 LSFG 4 */
_Static_assert(OFF_LISTS + ANY_PLANS * 2 * ANY_RING <= OFF_LSFG && OFF_LISTS + ANY_PLANS * 2 * ANY_RING <= OFF_FSR_CODE, "the lists end before the programs");
_Static_assert(OFF_LSFG + LSFG_ROOM <= OFF_FSR_DATA && OFF_LSFG_LAST + PROGRAMS_MOST <= OFF_MARK, "room behind LSFG's tables and programs");
static const char *const NAMES[] = {"MihawkGen", "FSR 3.1", "LSFG 4"};
static int made_guard, made_blur;
static uint32_t part[4]; /* where the game draws in its picture, if not all over */
static uint8_t tables[FSR_ANY_DATA], more[LSFG_ROOM]; /* those of the last steps, and of what comes before */
static uint8_t *file, *data; /* LSFG */
/* The tables of the generator's last steps, with the guard as it is set now. How many bytes and where; 0 = too large */
static uint32_t make_tables(uint32_t *at)
{
    made_guard = wish.guard;
    picture.guard = (float)made_guard / 100;
    /* the part of a frame for which a camera's shutter would be open */
    static const float SHUTTER[4] = {0, .2f, .45f, .9f};
    made_blur = wish.blur;
    picture.blur = SHUTTER[made_blur & 3];
    return (made_with == 2 ? lsfg_finish : made_with ? fsr_any_data : neural_finish)(&picture, tables, at);
}
static uint32_t part_of[2];
static int cramped; /* it could not be made large */
/* Where the game draws, from the squares that were not black. Only where it was told of a small screen, and only the sizes it may have
 * taken from that: in a corner, at a side or in the middle. 1 = known, 0 = too dark to tell */
static int drawn(uint32_t w, uint32_t h, uint32_t to[4])
{
    const uint32_t x = live.used_x, y = live.used_y;
    memset(to, 0, 16);
    if (!x || !y) return 0;
    const uint32_t from_x = (uint32_t)__builtin_ctz(x), from_y = (uint32_t)__builtin_ctz(y), to_x = 31 - (uint32_t)__builtin_clz(x), to_y = 31 - (uint32_t)__builtin_clz(y);
    #define SQUARES(at, size) ((at) / 128), (((at) + (size) - 1) / 128)
    const uint32_t tall[2] = {(uint32_t)live.as_small, 1080};
    for (int i = 0; i < 2; i++) for (uint32_t k = 0; k < 9; k++) {
        const uint32_t ph = tall[i], pw = ph / 9 * 16;
        if (!ph || ph >= h || pw >= w) continue;
        const uint32_t px = (w - pw) / 2 * (k % 3), py = (h - ph) / 2 * (k / 3), at[4] = {SQUARES(px, pw), SQUARES(py, ph)};
        if (from_x != at[0] || to_x != at[1] || from_y != at[2] || to_y != at[3]) continue;
        to[0] = px; to[1] = py; to[2] = pw; to[3] = ph;
        return 1;
    }
    /* all of it, or more than the part that was made large */
    if (part[2]) { const uint32_t at[4] = {SQUARES(part[0], part[2]), SQUARES(part[1], part[3])}; if (from_x < at[0] || to_x > at[1] || from_y < at[2] || to_y > at[3]) return 1; }
    return to_x == (w - 1) / 128 && to_y == (h - 1) / 128 && !from_x && !from_y;
}
static int make_lists(void)
{
    static uint8_t lists[ANY_PLANS * 2 * ANY_RING] __attribute__((aligned(8)));
    if (refresh() || live.now < 0 || live.stage != ANY_READY) return 0;
    if (live.lists_for != ~0u) { SET(lists_for, ~0u); nap(100); } /* they may be in use without added frames, too */
    const struct any_set set = live.sets[live.now];
    const uint32_t display = live.display, format = (uint32_t)(set.attribute[4] >> 56);
    const uint32_t w = set.w, h = set.h;
    say("display: %d buffers of %ux%u from %d in set %d, format %016llx, compressed %u, added picture %d (%x), first at %llx; attribute %016llx %016llx %016llx %016llx; 120 Hz offered %d, answer %x, the game chose an output %u times (%d), asked for the screen's size %u times, told %d", set.count, w, h, set.start, set.set, (unsigned long long)set.attribute[4], set.compressed, set.extra, (unsigned)live.rc_extra,
        (unsigned long long)set.at[0], (unsigned long long)set.attribute[0], (unsigned long long)set.attribute[1], (unsigned long long)set.attribute[2], (unsigned long long)set.attribute[3], live.offered, (unsigned)live.rc_output, live.mode_calls, live.game_mode, live.asked_size, live.as_small);
    if (set.count > PLAIN_MOST) { fail("Not supported in this game", "more display buffers than expected"); return -1; }
    if (set.compressed || (format != 0x80 && format != 0x81)) { fail("Not supported in this game", set.compressed ? "its pictures are compressed" : "unknown picture format"); return -1; }
    if (set.extra < 0) { fail("Not supported in this game", "the display takes no more pictures"); return -1; }
    memset(&picture, 0, sizeof picture);
    picture.va = live.va; picture.n = set.count; picture.plain = 1; picture.w = w; picture.h = h; picture.hdr = format == 0x81;
    if (w != part_of[0] || h != part_of[1]) memset(part, 0, sizeof part);
    part_of[0] = w; part_of[1] = h;
    memcpy(picture.part, part, sizeof part);
    picture.watch = live.as_small != 0;
    memcpy(picture.game, set.at, sizeof picture.game);
    for (int i = 0; i < set.extras; i++) picture.extra[i] = live.extra_at[i];
    struct any_list l[ANY_PLANS][2];
    #define LIST(plan, i) ((uint32_t *)(lists + ((plan) * 2 + (i)) * ANY_RING))
    memset(l, 0, sizeof l);
    /* a frame needs an added picture and the large one, while a third is on the screen. A game whose flips go ahead in small buffers of their own shows its own picture */
    cramped = part[2] && (set.extras < 3 || live.own > live.cpu_flips);
    if (cramped) { say("its picture stays small: %d pictures, own %llu", set.extras, (unsigned long long)live.own); memset(picture.part, 0, sizeof part); }
    made_with = wish.fsr;
    static uint8_t code[FSR_ROOM] __attribute__((aligned(8)));
    const uint32_t size = (uint32_t)(fsr_programs_end - fsr_programs);
    uint32_t at = 0, first = 0, before = 0;
    if (size > PROGRAMS_MOST) return -1;
    memcpy(code, fsr_programs, size);
    place_code((uint32_t *)code, FSR_ADDRESS_WORDS, sizeof FSR_ADDRESS_WORDS / 4, picture.va);
    if (send(OFF_MARK, zero, 0x1000)) return 0;
    if (made_with < 2) {
        const int net = !made_with;
        if ((net ? neural_end(&picture) : fsr_any_end(&picture)) > ANY_WORK || (net && !(before = neural_data(&picture, more, &first)))) { fail("Not supported in this game", "too large"); return -1; }
        if (send(OFF_FSR_CODE, code, size) || (net && send(first, more, before)) || send(OFF_FSR_DATA, zero, 0x1000)) return 0;
        if (net) {
            static uint8_t network[OFF_TABLES] __attribute__((aligned(8)));
            const uint32_t n = (uint32_t)(programs_end - programs);
            if (n > sizeof network) { fail("Not supported in this game", "the network's programs are too large"); return -1; }
            memcpy(network, programs, n);
            place_code((uint32_t *)network, ADDRESS_WORDS, sizeof ADDRESS_WORDS / 4, picture.va);
            if (send(0, network, n) || send(neural_weights(), weights, (uint32_t)(weights_end - weights))) return 0;
        }
    } else {
    if (!file) {
        FILE *f = fopen(LSFG_FILE, "rb");
        file = malloc(LSFG_MOST);
        data = malloc(LSFG_ROOM);
        const uint32_t n = f && file && data ? (uint32_t)fread(file, 1, LSFG_MOST, f) : 0;
        if (f) fclose(f);
        if (!n) { fail("LSFG file missing", "no file at " LSFG_FILE); return -1; }
        file_bytes = n;
    }
    const int usable = lsfg_open(file, file_bytes, w, h);
    if (usable <= 0) { fail(usable ? "Needs 4K, 1440p or 1080p" : "LSFG file is not valid", "LSFG: nothing for this size in the file"); return -1; }
    if (lsfg_end(&picture) > ANY_WORK) { fail("Not supported in this game", "LSFG: too large"); return -1; }
    before = make_lsfg_data(&picture, data);
    if (send(OFF_LSFG, data, before) || send(OFF_LSFG_CODE, data, make_lsfg_code(&picture, data)) || send(OFF_LSFG_LAST, code, size) || send(OFF_FSR_DATA, zero, 0x1000)) return 0;
    for (uint32_t done = 0; done < lsfg_empty(); done += sizeof zero) if (send(OFF_IMAGES + done, zero, lsfg_empty() - done < sizeof zero ? lsfg_empty() - done : sizeof zero)) return 0;
    }
    const uint32_t last = make_tables(&at);
    if (!last) { fail("Not supported in this game", "too large"); return -1; }
    if (send(at, tables, last)) return 0;
    for (int plan = 0; plan < ANY_PLANS; plan++) for (int i = 0; i < 2; i++) {
        const uint32_t n = (made_with == 2 ? make_lsfg_any : made_with ? make_fsr_any : make_neural)(&picture, LIST(plan, i), i, plan, &l[plan][i]);
        l[plan][i].words = (uint16_t)(n > ANY_WORDS ? 0xffff : n);
    }
    uint32_t longest = 0;
    for (int plan = 0; plan < ANY_PLANS; plan++) for (int i = 0; i < 2; i++) {
        if (l[plan][i].words > ANY_WORDS || (plan <= PLAN_HALF && !l[plan][i].words)) { fail("Not supported in this game", "the list is too long"); return -1; }
        if (l[plan][i].words) l[plan][i].words = (uint16_t)(list_clock(LIST(plan, i) + l[plan][i].words, picture.va + OFF_MARK + CLOCK + 8) - LIST(plan, i));
        if (l[plan][i].words > longest) longest = l[plan][i].words;
        if (l[plan][i].words && send(OFF_LISTS + ((uint32_t)plan * 2 + (uint32_t)i) * ANY_RING, LIST(plan, i), (l[plan][i].words * 4 + 7) & ~7u)) return 0;
    }
    memcpy(live.list, l, sizeof l);
    SET(off_lists, OFF_LISTS);
    SET(off_used, finish_used());
    SET(used_x, 0);
    SET(used_y, 0);
    SET(large, picture.part[2] != 0);
    SET(off_clock, OFF_MARK + CLOCK);
    SET(longest, longest);
    poke(game, FIELD(list), l, sizeof l);
    SET(lists_for, display);
    say("memory: %s, %d x %llu MB for %d added pictures%s, %u + %u calls by the game, given back %u for a piece of %llu MB; at first %llu MB free from %llx, ours at %llx, %llx and %llx; asked %llu MB in all", live.flexible ? "work block from the flexible pool" : "from the large pool", live.pictures, (unsigned long long)(live.picture_bytes >> 20), set.extras, l[PLAN_HALF][0].copied ? l[PLAN_THIRDS][0].copied ? " with copies up to 3x" : " with copies at 2x" : "", live.first_calls, live.memory_calls, live.given, (unsigned long long)(live.asked >> 20), (unsigned long long)(live.room_bytes >> 20), (unsigned long long)live.room_at, (unsigned long long)live.picture_phys[0],
        (unsigned long long)(live.pictures > 1 ? live.picture_phys[1] : 0), (unsigned long long)live.phys, (unsigned long long)(live.game_bytes >> 20));
    say("%s ready for %ux%u, %s; %u words", NAMES[made_with], w, h, picture.hdr ? "HDR" : "SDR", longest);
    return 1;
}
/* A game that closes soon after two starts with this is left alone until RKFG starts again. */
static int marked(int add)
{
    char path[96];
    int n = 0;
    snprintf(path, sizeof path, DIR "/closed-%s", game_title);
    FILE *f = fopen(path, "r");
    if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
    if (!add) return n;
    n = add > 0 ? n + 1 : 0;
    if (!n) unlink(path);
    else if ((f = fopen(path, "w"))) { fprintf(f, "%d", n); fclose(f); }
    return n;
}
/* ---- the pace. A game keeps the frame rate it has by itself: many count each frame as a fixed time, and would run too fast. So the
 * game is watched at 60 Hz without added frames first: 30 is its own rate, or it can do 60. Within that its frames last as many
 * refreshes as it needs, also 2 and 3 in turn, and the added pictures fill them. */
static struct { int own, sure, checks, held, slow, idle, high; double rate, checked, tried, wait; } pace;
/* So many pictures there can be for each frame: of ours one is on the screen, and one holds a small picture made large */
static int room_for(void)
{
    const int ours = live.now >= 0 ? live.sets[live.now].extras : 1, n = live.large ? ours - 1 : ours > 2 ? ours : ours + 1;
    return n < 2 ? 2 : n > 4 ? 4 : n;
}
static int many(void) { const int n = room_for(); return wish.most < n ? wish.most : n; }
/* What the game is held to, so that its pictures and the added ones come evenly. With a goal: the goal itself, or a half, a third or a
 * fourth of it, whichever it nearly reaches. Else a whole number of refreshes, if it is close to one: a few FPS are given up for one more
 * added picture, 43 becomes 40, and that 120. */
static double even(double rate)
{
    if (wish.goal) {
        int k = 1;
        while (k < many() && wish.goal / k > 30 && wish.goal / (double)k > rate * 1.06) k++;
        const double to = wish.goal / (double)k;
        return to <= 30 || to <= rate * 1.06 ? to : rate;
    }
    for (int k = 2; k <= 4; k++) if (120 / rate > k - (k > 2 && many() >= k ? .22 : .12) && 120 / rate < k + .12) return 120.0 / k;
    return rate;
}
/* At 60 Hz, once a second. 1: the game has to be looked at alone again */
static int look_again(double real, double held, double t)
{
    pace.held = held > .6 ? pace.held + 1 : 0;
    pace.sure = real > 28.5 && real < 31.5 ? pace.sure + 1 : 0;
    if (pace.checks < 2 ? pace.sure >= (pace.checks ? 60 : 10) : pace.held >= 5 && pace.checks < 8 && t - pace.checked > 20 * pace.checks) { pace.checks++; pace.checked = t; pace.sure = pace.held = 0; return 1; }
    return 0;
}
/* At 120 Hz, once a second */
static void follow(double real, double t)
{
    /* always so many pictures: then not more frames than the screen has places for */
    const double does = pace.own == 30 ? 30 : 60, most = wish.goal ? wish.goal : 120.0 / many(), top = wish.goal ? even(does < most ? does : most) : does < most ? does : most, was = pace.rate;
    static int goal, each; /* another mode: from the top again */
    if (!pace.high || goal != wish.goal || each != many() || pace.rate > top || pace.rate < 30) { pace.rate = top; pace.wait = 5; pace.tried = t; pace.slow = pace.idle = 0; goal = wish.goal; each = many(); }
    pace.slow = pace.rate <= 30 || real >= pace.rate * .975 ? 0 : pace.slow + (real < pace.rate * .93 ? 2 : 1); /* far too slow for 3 s, a little for 6 */
    pace.idle = pace.rate < top && real >= pace.rate * .97 ? pace.idle + 1 : 0;
    if (pace.slow >= 6) {
        if (t - pace.tried > 30) pace.wait = 5;
        else if (t - pace.tried < 8) pace.wait = pace.wait < 5 ? 5 : pace.wait < 80 ? pace.wait * 2 : pace.wait; /* the last try to go faster was for nothing */
        const double to = even(real) != real ? even(real) : even(real * 1.03);
        pace.rate = to < 30 ? 30 : to > pace.rate ? pace.rate : to;
        pace.slow = pace.idle = 0;
    } else if (pace.idle >= pace.wait) {
        const double to = even(pace.rate * (wish.goal ? 1.5 : 1.34));
        if (t - pace.tried < 10 && pace.wait > 2) pace.wait = 2; /* the last try went well */
        pace.rate = to > top ? top : to;
        pace.tried = t; pace.idle = 0;
    }
    if (pace.rate != was) say("the game may do %.1f FPS now (it did %.1f, its own is %d)", pace.rate, real, pace.own);
}
static void run_any(void)
{
    double second = now(), quiet = second, asked = 0, away = 0;
    const double begin = second;
    uint64_t calls = 0, added = 0;
    uint32_t waits = 0;
    uint32_t refreshes = 0, made_for = ~0u;
    int resting = 0, proven = 0, tries = 0, slow = 0, fast = 0, trial = 0, told = 1, asks = 0, above = 0;
    double own = 0; /* the game's own frame rate, seen without added frames */
    for (long n = 0;; n++, nap(10)) {
        const double t = now();
        const enum life life = n % 10 == 0 ? game_life(game) : ALIVE;
        if (life == GONE) return;
        if (life == STOPPED) { while (game_life(game) == STOPPED) nap(1000); second = now(); refresh(); calls = live.calls; added = live.added; refreshes = live.vblanks; waits = live.waits; continue; }
        if (n % 2 == 0) {
            const int awake = console_awake();
            if (awake == resting) { resting = !awake; SET(rest, resting); say(resting ? "going to rest" : "awake again"); }
            if (resting) continue;
        }
        if (t - second < 1 || refresh()) continue;
        const double took = t - second, real = (double)(live.calls - calls) / took, more = (double)(live.added - added) / took, hz = (uint32_t)(live.vblanks - refreshes) / took,
            held = live.calls > calls ? (double)(uint32_t)(live.waits - waits) / (double)(live.calls - calls) : 0;
        static uint64_t gpu_sum; static uint32_t gpu_n;
        const double gpu = live.gpu_n != gpu_n ? (double)(live.gpu_sum - gpu_sum) / (live.gpu_n - gpu_n) / 1e5 : 0;
        gpu_sum = live.gpu_sum; gpu_n = live.gpu_n;
        second = t; calls = live.calls; added = live.added; refreshes = live.vblanks; waits = live.waits;
        if (live.system & 2) away = t;
        if (live.high != (hz > 100 && hz < 140)) { SET(high, hz > 100 && hz < 140); say("output at %.0f Hz; the game chose %u times (%d), answer %x", hz, live.mode_calls, live.game_mode, (unsigned)live.rc_output); }
        const int home = away && t - away < 1.5, age = (int)(t - begin);
        if (!proven && age > 60 && live.on) { proven = 1; marked(-1); }
        if (age % 60 == 10 || (age < 180 && age % 20 == 10)) say("%.1f + %.1f FPS, %.0f Hz; %s %.2f ms on the GPU; %d pictures for a frame, %.2f refreshes; late %u, waits %u, stage %d (%x %x), sets %u, now %d, blind %llu, no room %llu, bad list %llu, no wait %llu, other %u, own %llu (%llx), grown %u, list flips %u, CPU flips %u", real, more, hz, made_with < 0 ? "-" : NAMES[made_with], gpu, live.each, live.length / 65536.0, live.late, live.waits, live.stage, (unsigned)live.rc_alloc, (unsigned)live.rc_map,
            live.sets_n, live.now, (unsigned long long)live.blind, (unsigned long long)live.no_room, (unsigned long long)live.bad_list, (unsigned long long)live.no_wait, live.other_handle, (unsigned long long)live.own, (unsigned long long)live.rc_submit, live.grown, live.dcb_flips, live.cpu_flips);
        if (!live.sets_n && live.calls > 300) { say("the display was set up before the hooks"); report(LATE, NULL); return; }
        if (live.stage != ANY_READY && live.calls > 300) { say("memory: stage %d, allocation %x, mapping %x, flexible %x, %d tries, largest piece %llu MB, %u + %u calls by the game, given back %u", live.stage, (unsigned)live.rc_alloc, (unsigned)live.rc_map, (unsigned)live.rc_flexible, live.tries, (unsigned long long)(live.largest >> 20), live.first_calls, live.memory_calls, live.given);
            if (learn()) fail("Restart the game once", "there will be room at the next start");
            else fail("Not enough memory in this game", "the game leaves no memory");
            return;
        }
        if (real < 1 || home) { report(home ? HOME : LOADING, NULL); quiet = t; continue; }
        const int wanted = wish.on;
        if (made_with >= 0 && (wanted || live.as_small) && wish.fsr != made_with && made_for != ~0u) { if (live.on) SET(on, 0); made_for = ~0u; say("generator: %s", NAMES[wish.fsr]); if (wanted) report(LOADING, NULL); continue; }
        if (!wanted && live.on) SET(on, 0);
        if (!live.on && live.high && live.force) { /* at 120 Hz it must not run too fast alone either */
            const uint64_t top = (uint64_t)((double)millisecond * 1000 / (pace.own == 30 ? 30.15 : 61.8));
            if (live.min_ticks != top) SET(min_ticks, top);
            const uint32_t least = pace.own == 30 ? 4 : 2;
            if (live.least != least) SET(least, least);
        }
        rates((unsigned)(real * 10 + .5), (unsigned)(more * 10 + .5), 1);
        lowest(pace.own == 60 ? 60 : 30);
        if (!wanted) { report(PAUSED, NULL); own = 0; trial = 0; if (!live.as_small) { quiet = t; continue; } } /* its picture may have to be made large all the same */
        /* 8 s of steady drawing before anything is changed, and the display must have settled */
        if (made_for != live.display) {
            if (live.on) SET(on, 0);
            if (wanted) report(LOADING, NULL);
            static uint32_t seen; static double since;
            if (seen != live.display) { seen = live.display; since = t; }
            if (t - quiet < 8 || t - since < 4) continue;
            const uint32_t display = live.display;
            const int r = make_lists();
            if (r < 0) return;
            if (r) { made_for = display; own = 0; trial = 0; } else if (++tries > 20) { fail("Restart the game", "the game did not take the data"); return; }
            continue;
        }
        if (live.as_small && live.now >= 0) {
            static uint32_t last[4];
            static int same;
            uint32_t here[4];
            if (drawn(live.sets[live.now].w, live.sets[live.now].h, here)) {
                same = memcmp(here, last, sizeof last) ? 0 : same + 1;
                memcpy(last, here, sizeof last);
                if (same >= (part[2] ? 1 : 2) && memcmp(here, part, sizeof part)) {
                    memcpy(part, here, sizeof part);
                    say("the game draws %ux%u at %u, %u of its picture%s", here[2] ? here[2] : live.sets[live.now].w, here[2] ? here[3] : live.sets[live.now].h, here[0], here[1], here[2] ? ": made large" : "");
                    if (live.on) SET(on, 0);
                    made_for = ~0u;
                    continue;
                }
            }
            SET(used_x, 0);
            SET(used_y, 0);
        }
        if (made_guard != wish.guard || made_blur != wish.blur) { uint32_t at = 0; const uint32_t n = make_tables(&at); if (n && send(at, tables, n)) made_guard = -1; }
        if (!wanted) continue;
        if (!live.on) { /* the game alone: how fast is it? */
            static double seen_fps[6]; /* the fastest of the last seconds: loading and menus make it slower, not faster */
            seen_fps[trial++ % 6] = real;
            own = 0; above = 0;
            for (int i = 0; i < 6 && i < trial; i++) { if (seen_fps[i] > own) own = seen_fps[i]; above += seen_fps[i] > 33; }
            if (trial < (live.high && pace.own ? 1 : 6)) { report(LOADING, NULL); continue; }
        }
        const int high = hz > 100 && hz < 140;
        if (live.high != high) SET(high, high);
        static double low; /* the refresh rate cannot be told for a moment while a television changes it */
        if (high) low = 0; else if (!low) low = t;
        if (!high && pace.high && t - low < 5) continue;
        if (!live.on && !high && above >= 3 && pace.own != 60) { pace.own = 60; remember(1); say("the game does %.1f FPS by itself at 60 Hz", own); }
        if (!live.on && !high && pace.checks && own > 28.5 && above < 3 && !pace.own) { pace.own = 30; say("30 FPS is the game's own"); }
        if (high && !pace.own) pace.own = 60; /* the game or an earlier start chose this output */
        if (!high && live.fn_offers && live.fn_output && ((pace.own == 60 && wish.goal != 60) || (pace.own && (wish.goal ? wish.goal : wish.most * 30) > 60))) {
            if (live.on && own > 45) SET(on, 0);
            if (asks < 4 && (!asks || t - asked > 30)) { asked = t; asks++; told = 0; SET(ask, 1); say("%.0f FPS by itself: asking for 120 Hz", own); }
            if (t - asked < 8 && !live.on) { report(LOADING, NULL); continue; }
            if (!told && t - asked > 8) { told = 1; say("no 120 Hz: offered %d, answer %x, %.0f Hz", live.offered, (unsigned)live.rc_output, hz); }
        }
        if (own > 45 && !high) { if (live.on) SET(on, 0); report(FAST, wish.goal == 60 ? "On, the game does 60 FPS by itself" : wish.force && !live.force && live.offered > 0 ? "Restart the game for 120 Hz" : NULL); continue; }
        if (!high && live.on && look_again(real, held, t)) { SET(on, 0); own = 0; trial = 0; report(LOADING, NULL); continue; }
        if (high) { if (!live.force) SET(force, 1); follow(real, t); } else pace.rate = 30;
        pace.high = high;
        const double length = (high ? 120 : 60) / pace.rate;
        /* so many pictures as fit into every one of the game's frames */
        const int each = !high ? 2 : wish.goal ? (int)(wish.goal / pace.rate + .5) : length < many() - .02 ? (int)(length + .02) : many();
        const uint32_t steps = (uint32_t)(length * 65536 + .5);
        const uint64_t ticks = (uint64_t)((double)millisecond * 1000 / (pace.rate * (pace.own == 30 ? 1.005 : 1.03)));
        const int queue = ((int)(length + .9) * wish.queue + 1) / 2;
        if (ticks != live.min_ticks) SET(min_ticks, ticks);
        if (each != live.each) { SET(each, each); say("%d pictures for each frame", each); }
        if (steps != live.length) SET(length, steps);
        if (queue != live.queue) SET(queue, queue);
        if (!live.on) { SET(on, 1); if (!fast) marked(1); fast = 1; say("on: %.1f FPS by itself, %.0f Hz", own, hz); }
        slow = live.on && live.each > 1 && more < 1 && real > 5 ? slow + 1 : 0;
        if (slow >= 8) { SET(on, 0); say("no added frame is shown: blind %llu, no room %llu, bad list %llu, no wait %llu", (unsigned long long)live.blind, (unsigned long long)live.no_room, (unsigned long long)live.bad_list, (unsigned long long)live.no_wait); report(FAILED, live.no_room ? "Not supported in this game" : "No added frames in this game"); nap(100); return; }
        const int few = high && many() < wish.most && (!wish.goal || pace.rate * each < wish.goal * .94);
        report(RUNNING, cramped ? "On, too little memory to enlarge" : few ? "On, too little memory for more" : NULL);
    }
}
void any_session(pid_t pid)
{
    game = pid;
    say("game %s", game_title);
    plan_file(0);
    if (!strncmp(game_title, "CUSA", 4)) fail("PS4 games are not supported", "a PS4 game");
    else if (marked(0) >= 2) fail("Skipped: this game crashed twice", "it closed twice soon after a start with added frames");
    else {
        const uint64_t a = __builtin_ia32_rdtsc();
        const double from = now();
        report(STARTING, NULL);
        int r = 0;
        /* until the game draws: at first without a pause, a library may set up the display right after it is loaded */
        while (r >= 0) {
            if (game_life(game) == GONE) {
                if (page) say("it closed before it had a picture: %u + %u calls for memory, %llu MB in all, ours %d pictures, stage %d, given back %u, sets %u, calls %llu", live.first_calls, live.memory_calls, (unsigned long long)(live.game_bytes >> 20), live.pictures, live.stage, live.given, live.sets_n, (unsigned long long)live.calls);
                if (page && !live.look && (plan.how == FIRST || plan.how == LESS)) { /* one that had pictures that way may have been closed by hand */
                    if (++plan.fails[plan.how - 1] >= (plan.good ? 3 : 1)) { say("only looked at the next time"); plan.how = LOOK; }
                    plan_file(1);
                }
                return;
            }
            if (page && !refresh() && live.sets_n && live.calls > 60) break;
            const double t = now() - from;
            if (page && !live.sets_n && live.calls > 300) break; /* run_any says so */
            if (t > 90) { fail("Not supported in this game", !page ? "the display libraries did not load" : "the game did not use its display through the calls that were found"); r = -1; break; }
            r = hold(game, 1) ? 1 : 0;
            if (r) r = step();
            hold(game, 0);
            nap(!page ? 2 : t < 5 ? 5 : t < 20 ? 15 : 50);
        }
        int all[HOOKED] = {0}, twice = 0;
        for (int i = 0; i < slots_n; i++) { all[slots[i].which]++; twice += slots[i].in > 1; }
        say("%d libraries looked at, %d imports in use (%d put back once): memory %d, buffers %d, flips %d in lists and %d by the CPU, submits %d, rate %d; sets %u, calls %llu", known_n, slots_n, twice, all[MEMSIZE], all[REGISTER], all[DCB_FLIP], all[CPU_FLIP], all[SUBMIT], all[RATE], live.sets_n, (unsigned long long)live.calls);
        if (now() - from < 1) nap(1000);
        millisecond = (uint64_t)((double)(__builtin_ia32_rdtsc() - a) / (now() - from) / 1000);
        if (r >= 0) {
            if (!live.look && live.sets_n && (plan.how == FIRST || plan.how == LESS) && (!plan.good || plan.fails[plan.how - 1])) { plan.good = 1; plan.fails[plan.how - 1] = 0; plan_file(1); }
            report(LOADING, NULL);
            run_any();
        }
    }
    while (game_life(game) != GONE) nap(300);
}
