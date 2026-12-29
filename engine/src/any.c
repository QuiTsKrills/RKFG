/* A game RKFG knows nothing of: a few functions it imports are replaced before it sets up its display, and LSFG 4, which needs
 * finished pictures only, makes the added frames. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include "any.h"
#include "lsfg.h"
#include "fsr.h"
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
extern const uint8_t fsr_programs[], fsr_programs_end[];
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
enum { MEMSIZE, REGISTER, DCB_FLIP, CPU_FLIP, SUBMIT, RATE, OUTPUT, ALLOCATE, ALLOCATE_MAIN, AVAILABLE, HOOKED, NAMES_N = HOOKED + 7 };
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
    {"libkernel.sprx", "sceKernelAvailableDirectMemorySize", "C0f7TJcbfac", ANY_AVAILABLE, offsetof(struct any, fn_available)}};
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
    if (m->room && !of_system(m)) { code = (m->room - 0x40 - ROOM) & ~15ULL; if (!executable(game, code, ROOM)) code = 0; }
    if (!code) { fail("Not supported in this game", "no room for the hooks"); return -1; }
    for (int k = 0; k < HOOKED; k++) memcpy((char *)&s + IMPORTS[k].field, &address[k], 8);
    s.magic = ANY_MAGIC;
    s.now = s.last = -1;
    s.gap = 1;
    s.queue = 2;
    s.slots = 2;
    s.share = 65536;
    s.pictures_wanted = wish.adaptive ? ANY_EXTRAS : 1;
    s.lists_for = ~0u;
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
    say("hooks at %llx", (unsigned long long)code);
    return 1;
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
    const int32_t force = wish.force && v[3] && v[4];
    poke(game, FIELD(force), &force, 4);
    say("display hooks; Force 120 Hz %s", force ? "on" : wish.force ? "on, but the calls for it are missing" : "off");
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
static int made_with; /* the generator in place: 1 FSR 3.1, 2 LSFG 4 */
static int make_lists(void)
{
    static uint8_t *file, *data;
    static uint8_t lists[ANY_PLANS * 2 * ANY_RING] __attribute__((aligned(8)));
    if (refresh() || live.now < 0 || live.stage != ANY_READY) return 0;
    const struct any_set set = live.sets[live.now];
    const uint32_t display = live.display, format = (uint32_t)(set.attribute[4] >> 56);
    const uint32_t w = set.w, h = set.h;
    say("display: %d buffers of %ux%u from %d in set %d, format %016llx, compressed %u, added picture %d (%x), first at %llx; attribute %016llx %016llx %016llx %016llx; 120 Hz offered %d, answer %x, the game chose an output %u times (%d)", set.count, w, h, set.start, set.set, (unsigned long long)set.attribute[4], set.compressed, set.extra, (unsigned)live.rc_extra,
        (unsigned long long)set.at[0], (unsigned long long)set.attribute[0], (unsigned long long)set.attribute[1], (unsigned long long)set.attribute[2], (unsigned long long)set.attribute[3], live.offered, (unsigned)live.rc_output, live.mode_calls, live.game_mode);
    if (set.count > PLAIN_MOST) { fail("Not supported in this game", "more display buffers than expected"); return -1; }
    if (set.compressed || (format != 0x80 && format != 0x81)) { fail("Not supported in this game", set.compressed ? "its pictures are compressed" : "unknown picture format"); return -1; }
    if (set.extra < 0) { fail("Not supported in this game", "the display takes no more pictures"); return -1; }
    memset(&picture, 0, sizeof picture);
    picture.va = live.va; picture.n = set.count; picture.plain = 1; picture.w = w; picture.h = h; picture.hdr = format == 0x81;
    memcpy(picture.game, set.at, sizeof picture.game);
    picture.extra = live.extra_at[0];
    picture.extra2 = set.extras > 1 ? live.extra_at[1] : 0;
    picture.extra3 = set.extras > 2 ? live.extra_at[2] : 0;
    struct any_list l[ANY_PLANS][2];
    #define LIST(plan, i) ((uint32_t *)(lists + ((plan) * 2 + (i)) * ANY_RING))
    memset(l, 0, sizeof l);
    made_with = wish.fsr;
    if (made_with == 1) {
        static uint8_t code[OFF_FSR_TABLES - OFF_FSR_CODE] __attribute__((aligned(8))), tables[FSR_ANY_DATA];
        const uint32_t size = (uint32_t)(fsr_programs_end - fsr_programs);
        uint32_t at = 0;
        const uint32_t own = fsr_any_end(&picture) <= ANY_WORK && size <= sizeof code ? fsr_any_data(&picture, tables, &at) : 0;
        if (!own) { fail("Not supported in this game", "FSR: too large"); return -1; }
        memcpy(code, fsr_programs, size);
        place_code((uint32_t *)code, FSR_ADDRESS_WORDS, sizeof FSR_ADDRESS_WORDS / 4, picture.va);
        for (int plan = 0; plan < ANY_PLANS; plan++) for (int i = 0; i < 2; i++) l[plan][i].words = make_fsr_any(&picture, LIST(plan, i), i, plan, &l[plan][i]);
        if (send(OFF_MARK, zero, 0x1000) || send(OFF_FSR_CODE, code, size) || send(at, tables, own) || send(OFF_FSR_DATA, zero, 0x1000)) return 0;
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
    if (OFF_IMAGES + lsfg_memory() > ANY_WORK) { fail("Not supported in this game", "LSFG: too large"); return -1; }
    /* its file knows a half and the thirds */
    for (int i = 0; i < 2; i++) {
        l[PLAN_HALF][i].words = make_lsfg_any(&picture, LIST(PLAN_HALF, i), i, 1, &l[PLAN_HALF][i]);
        if (picture.extra2) l[PLAN_THIRDS][i].words = make_lsfg_any(&picture, LIST(PLAN_THIRDS, i), i, 2, &l[PLAN_THIRDS][i]);
        l[PLAN_NONE][i] = l[PLAN_HALF][i]; /* runs too, for what the next frame needs */
        memcpy(LIST(PLAN_NONE, i), LIST(PLAN_HALF, i), ANY_RING);
    }
    const uint32_t size = make_lsfg_data(&picture, data);
    if (send(OFF_MARK, zero, 0x1000) || send(OFF_LSFG, data, size)) return 0;
    for (uint32_t done = 0; done < lsfg_empty(); done += sizeof zero) if (send(OFF_IMAGES + done, zero, lsfg_empty() - done < sizeof zero ? lsfg_empty() - done : sizeof zero)) return 0;
    }
    uint32_t longest = 0;
    for (int plan = 0; plan < ANY_PLANS; plan++) for (int i = 0; i < 2; i++) {
        if (l[plan][i].words > ANY_WORDS || (plan <= PLAN_HALF && !l[plan][i].words)) { fail("Not supported in this game", "the list is too long"); return -1; }
        if (l[plan][i].words > longest) longest = l[plan][i].words;
        if (l[plan][i].words && send(OFF_LISTS + ((uint32_t)plan * 2 + (uint32_t)i) * ANY_RING, LIST(plan, i), (l[plan][i].words * 4 + 7) & ~7u)) return 0;
    }
    memcpy(live.list, l, sizeof l);
    SET(off_lists, OFF_LISTS);
    SET(longest, longest);
    poke(game, FIELD(list), l, sizeof l);
    SET(lists_for, display);
    say("memory: %s, %d x %llu MB for %d added pictures, %u + %u calls by the game, given back %u", live.flexible ? "work block from the flexible pool" : "from the large pool", live.pictures, (unsigned long long)(live.picture_bytes >> 20), set.extras, live.first_calls, live.memory_calls, live.given);
    say("%s ready for %ux%u, %s; %u words", made_with == 1 ? "FSR 3.1" : "LSFG 4", w, h, picture.hdr ? "HDR" : "SDR", longest);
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
/* How long a frame of the game stays, in refreshes of the screen; follows the game when it gets slower or has time to spare. */
static struct { int slots, best, slow, idle; double since, wait; } pacing;
static void start_pace(double own, int high, double t)
{
    pacing.best = !high ? 2 : own > 45 ? 2 : own > 36 ? 3 : 4;
    pacing.slots = pacing.best;
    pacing.slow = pacing.idle = 0;
    pacing.since = t;
    pacing.wait = 10;
}
static void follow(double real, double held, int high, double t)
{
    if (!high) { pacing.slots = 2; return; }
    const double pace = 120.0 / pacing.slots;
    pacing.slow = pacing.slots < 4 && real < pace * (pacing.slots == 2 ? .78 : .86) ? pacing.slow + 1 : 0;
    pacing.idle = pacing.slots > pacing.best && real > pace * .97 && held > .9 ? pacing.idle + 1 : 0;
    if (pacing.slow >= 4) {
        if (t - pacing.since < 15 && pacing.wait < 160) pacing.wait *= 2; /* the last try to go faster did not last */
        pacing.slots++; pacing.since = t; pacing.slow = 0;
    } else if (pacing.idle >= pacing.wait) { pacing.slots--; pacing.since = t; pacing.idle = 0; }
    else return;
    say("the game now has %d refreshes for a frame (%.0f FPS, held %.0f%%)", pacing.slots, real, held * 100);
}
static void run_any(void)
{
    double second = now(), quiet = second, asked = 0, away = 0;
    const double begin = second;
    uint64_t calls = 0, added = 0;
    uint32_t waits = 0;
    uint32_t refreshes = 0, made_for = ~0u;
    int resting = 0, proven = 0, tries = 0, slow = 0, fast = 0, trial = 0, told = 1, asks = 0;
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
        second = t; calls = live.calls; added = live.added; refreshes = live.vblanks; waits = live.waits;
        if (live.system & 2) away = t;
        if (live.high != (hz > 100 && hz < 140)) { SET(high, hz > 100 && hz < 140); say("output at %.0f Hz; the game chose %u times (%d), answer %x", hz, live.mode_calls, live.game_mode, (unsigned)live.rc_output); }
        const int home = away && t - away < 1.5, age = (int)(t - begin);
        if (!proven && age > 60 && live.on) { proven = 1; marked(-1); }
        if (age % 60 == 10 || (age < 180 && age % 20 == 10)) say("%.1f + %.1f FPS, %.0f Hz; late %u, waits %u, stage %d (%x %x), sets %u, now %d, blind %llu, no room %llu, bad list %llu, no wait %llu, other %u, own %llu (%llx), grown %u, list flips %u, CPU flips %u", real, more, hz, live.late, live.waits, live.stage, (unsigned)live.rc_alloc, (unsigned)live.rc_map,
            live.sets_n, live.now, (unsigned long long)live.blind, (unsigned long long)live.no_room, (unsigned long long)live.bad_list, (unsigned long long)live.no_wait, live.other_handle, (unsigned long long)live.own, (unsigned long long)live.rc_submit, live.grown, live.dcb_flips, live.cpu_flips);
        if (!live.sets_n && live.calls > 300) { say("the display was set up before the hooks"); report(LATE, NULL); return; }
        if (live.stage != ANY_READY && live.calls > 300) { say("memory: stage %d, allocation %x, mapping %x, flexible %x, %d tries, largest piece %llu MB, %u + %u calls by the game, given back %u", live.stage, (unsigned)live.rc_alloc, (unsigned)live.rc_map, (unsigned)live.rc_flexible, live.tries, (unsigned long long)(live.largest >> 20), live.first_calls, live.memory_calls, live.given); fail("Not enough memory in this game", "the game leaves no memory"); return; }
        if (real < 1 || home) { report(home ? HOME : LOADING, NULL); quiet = t; continue; }
        const int wanted = wish.on && wish.fsr;
        if (made_with && wanted && wish.fsr != made_with && made_for != ~0u) { if (live.on) SET(on, 0); made_for = ~0u; say("generator: %s", wish.fsr == 1 ? "FSR 3.1" : "LSFG 4"); report(LOADING, NULL); continue; }
        if (!wanted && live.on) SET(on, 0);
        rates((unsigned)(real * 10 + .5), (unsigned)(more * 10 + .5), 1);
        lowest(own > 45 ? 60 : 30);
        if (!wanted) { report(wish.on ? FAILED : PAUSED, wish.on ? "Choose FSR 3.1 or LSFG 4" : NULL); quiet = t; own = 0; trial = 0; continue; }
        /* 8 s of steady drawing before anything is changed, and the display must have settled */
        if (made_for != live.display) {
            if (live.on) SET(on, 0);
            report(LOADING, NULL);
            static uint32_t seen; static double since;
            if (seen != live.display) { seen = live.display; since = t; }
            if (t - quiet < 8 || t - since < 4) continue;
            const uint32_t display = live.display;
            const int r = make_lists();
            if (r < 0) return;
            if (r) { made_for = display; own = 0; trial = 0; } else if (++tries > 20) { fail("Restart the game", "the game did not take the data"); return; }
            continue;
        }
        if (!live.on) { /* the game alone: how fast is it? */
            static double seen_fps[6]; /* the fastest of the last seconds: loading and menus make it slower, not faster */
            seen_fps[trial++ % 6] = real;
            own = 0;
            for (int i = 0; i < 6 && i < trial; i++) if (seen_fps[i] > own) own = seen_fps[i];
            if (trial < 6) { report(LOADING, NULL); continue; }
        }
        const int quick = own > 45, high = hz > 100 && hz < 140;
        if (live.high != high) SET(high, high);
        if ((wish.force || wish.target > 60) && !high && live.fn_offers && live.fn_output && (quick || wish.adaptive)) {
            if (live.on && quick) SET(on, 0);
            if (asks < (quick ? 5 : 2) && (!asks || t - asked > 30)) { asked = t; asks++; told = 0; SET(ask, 1); say("%.0f FPS by itself: asking for 120 Hz", own); }
            if (t - asked < 8 && !live.on) { report(LOADING, NULL); continue; }
            if (!told && t - asked > 8) { told = 1; say("no 120 Hz: offered %d, answer %x, %.0f Hz", live.offered, (unsigned)live.rc_output, hz); }
        }
        if (quick && !high) { if (live.on) SET(on, 0); report(FAST, NULL); continue; }
        if (!live.on) start_pace(own, high, t); else follow(real, held, high, t);
        const double screen = high ? 120 : 60, pace = screen / pacing.slots;
        /* the game's own pace is the least; four times that, and what the screen shows, the most */
        double goal = wish.adaptive ? wish.target : pace * 2;
        if (goal > screen) goal = screen;
        if (goal < pace) goal = pace;
        const uint32_t share = (uint32_t)(goal / screen * 65536 + .5);
        const uint64_t ticks = (uint64_t)((double)millisecond * 1000 / (pace * 1.03));
        const int queue = (pacing.slots * wish.queue + 1) / 2;
        if (ticks != live.min_ticks) SET(min_ticks, ticks);
        if (pacing.slots != live.slots) SET(slots, pacing.slots);
        if (share != live.share) { SET(share, share); say("goal: %.0f FPS on %.0f Hz, the game at up to %.0f", goal, screen, pace); }
        if (queue != live.queue) SET(queue, queue);
        if (!live.on) { SET(on, 1); if (!fast) marked(1); fast = 1; say("on: %.1f FPS by itself, %.0f Hz", own, hz); }
        slow = live.on && more < 1 && real > 5 && goal > pace * 1.1 ? slow + 1 : 0;
        if (slow >= 8) { SET(on, 0); say("no added frame is shown: blind %llu, no room %llu, bad list %llu, no wait %llu", (unsigned long long)live.blind, (unsigned long long)live.no_room, (unsigned long long)live.bad_list, (unsigned long long)live.no_wait); report(FAILED, live.no_room ? "Not supported in this game" : "No added frames in this game"); nap(100); return; }
        const int few = wish.adaptive && goal > pace * 2 && live.now >= 0 && live.sets[live.now].extras < (goal > pace * 3 ? 3 : 2);
        report(RUNNING, few ? live.pictures_wanted < ANY_EXTRAS ? "On, restart the game for this target" : "On, too little memory for more" : NULL);
    }
}
void any_session(pid_t pid)
{
    game = pid;
    say("game %s", game_title);
    if (!strncmp(game_title, "CUSA", 4)) fail("PS4 games are not supported", "a PS4 game");
    else if (marked(0) >= 2) fail("Skipped: this game crashed twice", "it closed twice soon after a start with added frames");
    else {
        const uint64_t a = __builtin_ia32_rdtsc();
        const double from = now();
        report(STARTING, NULL);
        int r = 0;
        double next = 0;
        /* until the game draws: at first without a pause, a library may set up the display right after it is loaded */
        while (r >= 0) {
            if (game_life(game) == GONE) return;
            if (page && !refresh() && live.sets_n && live.calls > 60) break;
            const double t = now() - from;
            if (page && !live.sets_n && live.calls > 300) break; /* run_any says so */
            if (t > 90) { fail("Not supported in this game", !page ? "the display libraries did not load" : "the game did not use its display through the calls that were found"); r = -1; break; }
            if (!wish.fsr && t >= next) { report(FAILED, "Choose FSR 3.1 or LSFG 4"); next = t + 1; }
            r = hold(game, 1) ? step() : 0;
            hold(game, 0);
            nap(!page ? 2 : t < 5 ? 5 : t < 20 ? 15 : 50);
        }
        int all[HOOKED] = {0}, twice = 0;
        for (int i = 0; i < slots_n; i++) { all[slots[i].which]++; twice += slots[i].in > 1; }
        say("%d libraries looked at, %d imports in use (%d put back once): memory %d, buffers %d, flips %d in lists and %d by the CPU, submits %d, rate %d; sets %u, calls %llu", known_n, slots_n, twice, all[MEMSIZE], all[REGISTER], all[DCB_FLIP], all[CPU_FLIP], all[SUBMIT], all[RATE], live.sets_n, (unsigned long long)live.calls);
        if (now() - from < 1) nap(1000);
        millisecond = (uint64_t)((double)(__builtin_ia32_rdtsc() - a) / (now() - from) / 1000);
        if (r >= 0) { report(LOADING, NULL); run_any(); }
    }
    while (game_life(game) != GONE) nap(300);
}
