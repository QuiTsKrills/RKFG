/* The console: processes, the game's memory, rest mode, log and status.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include "textures.h"
#include <errno.h>
#include <pthread.h>
#include <ps5/kernel.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>
#ifndef P_WEXIT
#define P_WEXIT 0x2000
#endif
struct app { uint32_t id; uint64_t a; char title[14]; char b[256]; };
_Static_assert(offsetof(struct app, title) == 16, "the title ID is at 16");
int sceKernelGetAppInfo(pid_t, struct app *);
int sceKernelOpenEventFlag(intptr_t *, const char *);
int sceKernelPollEventFlag(intptr_t, uint64_t, unsigned, uint64_t *);

double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
void nap(unsigned ms) { usleep(ms * 1000); }
void say(const char *fmt, ...)
{
    static double first;
    if (!first) first = now();
    struct stat st;
    if (!stat(DIR "/engine.log", &st) && st.st_size > 262144) rename(DIR "/engine.log", DIR "/engine.old.log");
    FILE *f = fopen(DIR "/engine.log", "a");
    if (!f) return;
    fprintf(f, "%8.2f ", now() - first);
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fputc('\n', f);
    fflush(f);
    fsync(fileno(f)); /* so that the last line is there after a crash of the console */
    fclose(f);
}

/* ---- status and wishes: a thread of its own, so a long search never looks like a hang */
struct wish wish = {1, 55, 49, 1, 2, 0, 0, 60};
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static volatile int quit, asleep;
static struct { int phase, user, lowest; unsigned game10, added10; char why[128]; } said = {WAITING, 1, 30, 0, 0, ""};
void report(enum phase phase, const char *why)
{
    pthread_mutex_lock(&lock);
    if (said.phase != (int)phase) said.game10 = said.added10 = 0;
    said.phase = phase;
    snprintf(said.why, sizeof said.why, "%s", why ? why : "");
    pthread_mutex_unlock(&lock);
}
void rates(unsigned game10, unsigned added10, int user)
{
    pthread_mutex_lock(&lock);
    said.game10 = game10; said.added10 = added10; said.user = user;
    pthread_mutex_unlock(&lock);
}
void lowest(int fps) { said.lowest = fps; }
static void write_state(void)
{
    FILE *f = fopen(DIR "/state.new", "w");
    if (!f) return;
    pthread_mutex_lock(&lock);
    fprintf(f, "%d %ld %d %u %u %d %d %s\n", (int)getpid(), (long)time(NULL), said.phase, said.game10, said.added10, said.user, said.lowest, said.why);
    pthread_mutex_unlock(&lock);
    if (!fclose(f)) rename(DIR "/state.new", DIR "/state");
}
static void read_wish(void)
{
    FILE *f = fopen(DIR "/switch", "r");
    if (!f) return;
    int on, percent, fixes, queue, target, fsr, force;
    char id[32];
    if (fscanf(f, "%d %d %d %d %d %d %d %31s", &on, &percent, &fixes, &queue, &target, &fsr, &force, id) == 8) {
        if (percent == 50 || percent == 55 || percent == 60) wish.percent = percent;
        wish.fixes = (fixes & 0x37) | 1;
        wish.fsr = fsr >= 0 && fsr <= 2 ? fsr : 0;
        wish.force = force & 1;
        wish.adaptive = force >> 1 & 1;
        wish.queue = queue == 3 ? 3 : 2;
        wish.target = target < 30 ? 30 : target > 120 ? 120 : target;
        wish.current = !strcmp(id, ENGINE_ID);
        wish.on = on == 1;
    }
    fclose(f);
}
static void *reports(void *unused)
{
    (void)unused;
    for (int n = 0; !quit; n++) {
        if (!asleep) { read_wish(); if (n % 2 == 0) write_state(); }
        nap(500);
    }
    return NULL;
}
void start_reports(void) { read_wish(); write_state(); if (pthread_create(&thread, NULL, reports, NULL)) say("no thread for the status"); }
void end_reports(void) { quit = 1; pthread_join(thread, NULL); write_state(); }

/* ---- the game */
static int process(pid_t pid, struct kinfo_proc *k)
{
    static union { struct kinfo_proc k; char room[4096]; } u;
    size_t n = sizeof u;
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
    if (sysctl(mib, 4, &u, &n, NULL, 0)) return errno == ESRCH ? 0 : -1;
    if (n < offsetof(struct kinfo_proc, ki_stat) + 1) return -1;
    memcpy(k, &u.k, sizeof *k);
    return 1;
}
enum life game_life(pid_t pid)
{
    struct kinfo_proc k;
    const int r = process(pid, &k);
    if (r <= 0) return r ? ALIVE : GONE; /* an answer that makes no sense stops nothing */
    if (k.ki_flag & P_WEXIT || k.ki_stat == 5) return GONE;
    return k.ki_stat == 4 || k.ki_flag & 0xe0000 ? STOPPED : ALIVE;
}
char game_title[16];
pid_t find_game(void)
{
    static char *list;
    static size_t room;
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t n = 0;
    if (sysctl(mib, 4, NULL, &n, NULL, 0)) return -1;
    if (n + 16384 > room) { free(list); room = n + 65536; list = malloc(room); if (!list) { room = 0; return -1; } }
    n = room;
    if (sysctl(mib, 4, list, &n, NULL, 0)) return -1;
    for (char *p = list; p < list + n;) {
        const struct kinfo_proc *k = (const struct kinfo_proc *)p;
        if (k->ki_structsize <= 0) break;
        p += k->ki_structsize;
        if (strcmp(k->ki_comm, "eboot.bin") || k->ki_flag & P_WEXIT || k->ki_stat == 5) continue;
        struct app a;
        memset(&a, 0, sizeof a);
        const int rc = sceKernelGetAppInfo(k->ki_pid, &a);
        /* every PS5 game but RKFG Test; PS4 games (CUSA) draw in another way */
        if (!rc && (!strncmp(a.title, "PPSA", 4) || !strncmp(a.title, "CUSA", 4)) && strncmp(a.title, "PPSA99317", 9)) { snprintf(game_title, sizeof game_title, "%.9s", a.title);
            char hex[2 * 48 + 1];
            for (int i = 0; i < 48; i++) snprintf(hex + 2 * i, 3, "%02x", (unsigned char)a.b[i]);
            say("what the system knows of %s: %s", game_title, hex);
            return k->ki_pid;
        }
        static pid_t told;
        static int answer = -1;
        if (k->ki_pid != told || (rc != 0) != answer) { told = k->ki_pid; answer = rc != 0; say("process %d is %.9s (%x)", (int)told, a.title, (unsigned)rc); }
    }
    return -1;
}
static int held;
/* 1 = it stands still; the moment after is for what it was just doing in the kernel */
int hold(pid_t pid, int on)
{
    if (!on) { if (held) kill(pid, SIGCONT); held = 0; return 1; }
    held = !kill(pid, SIGSTOP);
    for (int i = 0; held && i < 20; i++) {
        const enum life l = game_life(pid);
        if (l == GONE) break;
        nap(1);
        if (l == STOPPED) return 1;
    }
    return 0;
}
/* Nothing is read or written once the game is leaving or suspended: that can take the console down. */
static int reachable(pid_t pid) { const enum life l = game_life(pid); return l == ALIVE || (l == STOPPED && held); }
int peek(pid_t pid, uint64_t at, void *to, size_t n) { return reachable(pid) ? kernel_proc_copyout(pid, (intptr_t)at, to, n) : -1; }
int poke(pid_t pid, uint64_t at, const void *from, size_t n)
{
    const uint8_t *p = from;
    while (n) { /* the SDK's copy may write past the end across a 4 KB border */
        size_t part = 0x1000 - (at & 0xfff);
        if (part > n) part = n;
        if (!reachable(pid) || kernel_proc_copyin(pid, p, (intptr_t)at, part)) return -1;
        at += part; p += part; n -= part;
    }
    return 0;
}
static int matches(pid_t pid, uint64_t at, const void *what, size_t n)
{
    uint8_t back[0x400];
    for (size_t done = 0, part; done < n; done += part) {
        part = n - done < sizeof back ? n - done : sizeof back;
        if (peek(pid, at + done, back, part) || memcmp(back, (const uint8_t *)what + done, part)) return 0;
    }
    return 1;
}
int patch(pid_t pid, uint64_t at, const void *from, size_t n)
{
    if (!poke(pid, at, from, n) && matches(pid, at, from, n)) return 0;
    if (!reachable(pid)) return -1;
    const intptr_t page = (intptr_t)(at & ~0x3fffULL);
    const size_t size = (size_t)(((at + n + 0x3fff) & ~0x3fffULL) - (uint64_t)page);
    const int before = kernel_get_vmem_protection(pid, page, size);
    if (kernel_mprotect(pid, page, size, 7)) return -1;
    const int bad = poke(pid, at, from, n) || !matches(pid, at, from, n);
    if (before >= 0) kernel_mprotect(pid, page, size, before);
    return bad ? -1 : 0;
}
int executable(pid_t pid, uint64_t at, size_t n)
{
    const uint64_t page = at & ~0x3fffULL, end = (at + n + 0x3fff) & ~0x3fffULL;
    if (!reachable(pid)) return 0;
    kernel_mprotect(pid, (intptr_t)page, end - page, 7); /* its answer can be wrong; the pages are asked instead */
    for (uint64_t p = page; p < end; p += 0x4000)
        for (int i = 0; i < 2; i++) {
            const int have = kernel_get_vmem_protection(pid, (intptr_t)p, 0x4000);
            if (have < 0 || (have & 7) != 7) return 0;
        }
    return 1;
}
/* the kernel's records of the program and the libraries loaded with it, in any order */
static int in_kernel(uint64_t at) { return at >= 0xFFFF800000000000ULL && !(at & 7); }
static struct { pid_t pid; int n; uint64_t at[512]; struct module_info m[512]; double when; int listed[512], listed_n; } seen;
/* A text in the kernel; not a byte is asked of a page that it does not reach */
static void kernel_text(uint64_t at, char *to, size_t most)
{
    size_t n = 0;
    memset(to, 0, most);
    while (n + 1 < most) {
        size_t part = 0x1000 - ((at + n) & 0xfff);
        if (part > most - 1 - n) part = most - 1 - n;
        if (kernel_copyout((intptr_t)(at + n), to + n, part)) { to[n] = 0; return; }
        if (memchr(to + n, 0, part)) return;
        n += part;
    }
}
/* Walks the list. The system may be working on it, and a wrong address asked of the kernel stops the console: so the process has to be
 * held, a record is read once and then remembered, and what does not look like a finished record is left for the next time. */
static void walk(pid_t pid)
{
    struct { uint64_t next, path, a[2]; uint32_t references; uint64_t handle, base, size, text, data, data_size, b, c, entry, d, virtual_base;
        uint32_t tls; uint64_t tls_init, tls_init_size, tls_size, tls_offset, tls_align, got, e[6], init, fini, unwind_header, unwind_header_size, unwind, unwind_size;
        int32_t status, flags; uint64_t f[5], tables; } m;
    struct { uint64_t list[2], system; uint32_t references; uint64_t size, symbols, symbols_size, names, names_size, jumps, jumps_size, others, others_size; } t;
    if (seen.pid != pid) { seen.pid = pid; seen.n = 0; }
    seen.listed_n = 0;
    seen.when = now();
    if (!reachable(pid)) return;
    const intptr_t proc = kernel_get_proc(pid);
    uint64_t at = 0;
    /* The list starts with its head, which is no record: only its first word means anything. */
    if (!proc || kernel_copyout(proc + 0x3e8, &at, 8) || !in_kernel(at) || kernel_copyout((intptr_t)at, &at, 8)) return;
    for (int i = 0; in_kernel(at) && i < 512; i++) {
        int k = 0;
        while (k < seen.n && seen.at[k] != at) k++;
        if (k < seen.n) {
            struct { uint64_t next, path, a[2]; uint32_t references; uint64_t handle, base; } start;
            if (kernel_copyout((intptr_t)at, &start, sizeof start)) return;
            if (start.base == seen.m[k].base) { seen.listed[seen.listed_n++] = k; at = start.next; continue; }
        }
        if (kernel_copyout((intptr_t)at, &m, sizeof m)) return;
        const uint64_t here = at;
        at = m.next;
        if (k == 512 || m.base < 0x10000 || m.base >> 44 || m.base & 0x3fff || !m.size || m.size >> 33 || m.path < 0xFFFF800000000000ULL || !in_kernel(m.tables)) continue;
        if (kernel_copyout((intptr_t)m.tables, &t, sizeof t) || !in_kernel(t.symbols) || t.names < 0xFFFF800000000000ULL) continue;
        struct module_info *o = &seen.m[k];
        memset(o, 0, sizeof *o);
        o->base = m.base; o->size = m.size; o->text = m.text; o->data = m.data; o->data_size = m.data_size; o->virtual_base = m.virtual_base;
        const uint64_t end = m.unwind + m.unwind_size;
        if (m.unwind && m.unwind_size >= 0x10000 && m.unwind >= m.base && end <= m.base + m.size) o->room = end;
        kernel_text(m.path, o->path, sizeof o->path);
        o->symbols = t.symbols; o->symbols_size = t.symbols_size; o->names = t.names; o->names_size = t.names_size;
        o->jumps[0] = t.jumps; o->jumps_size[0] = t.jumps_size; o->jumps[1] = t.others; o->jumps_size[1] = t.others_size;
        seen.at[k] = here;
        if (k == seen.n) seen.n++;
        seen.listed[seen.listed_n++] = k;
    }
}
int modules(pid_t pid, struct module_info *to, int most)
{
    walk(pid);
    int n = 0;
    for (; n < seen.listed_n && n < most; n++) to[n] = seen.m[seen.listed[n]];
    return n;
}
int kernel_read(uint64_t at, void *to, size_t n) { return at < 0xFFFF800000000000ULL || at + n < at ? -1 : kernel_copyout((intptr_t)at, to, n); }
uint64_t code_room(pid_t pid, size_t n)
{
    walk(pid);
    for (int i = 0; i < seen.listed_n; i++) {
        const struct module_info *m = &seen.m[seen.listed[i]];
        if (m->base == GAME) return m->room ? (m->room - 0x40 - n) & ~15ULL : 0;
    }
    return 0;
}
char *nid_encode(const char *, char[12]); /* the SDK's */
/* A library's table of names is read once and kept. */
uint64_t symbol(pid_t pid, const char *lib, const char *name)
{
    struct entry { uint32_t name; uint8_t info, other; uint16_t part; uint64_t value, size; };
    static struct { pid_t pid; char lib[32]; uint64_t base, n, names_n; struct entry *entries; char *names; } kept[8];
    int k = 0;
    while (k < 8 && !(kept[k].pid == pid && !strcmp(kept[k].lib, lib))) k++;
    if (k == 8) {
        if (seen.pid != pid || now() - seen.when > .004) walk(pid);
        const struct module_info *m = 0;
        for (int i = 0; i < seen.listed_n && !m; i++) {
            const char *file = strrchr(seen.m[seen.listed[i]].path, '/');
            if (file && !strcmp(file + 1, lib)) m = &seen.m[seen.listed[i]];
        }
        if (!m || m->symbols_size - 1 >= 0x1000000 || m->names_size - 1 >= 0x1000000) return 0;
        for (k = 0; k < 8 && kept[k].pid == pid;) k++;
        if (k == 8) return 0;
        free(kept[k].entries); free(kept[k].names);
        memset(&kept[k], 0, sizeof kept[k]);
        kept[k].entries = malloc(m->symbols_size); kept[k].names = calloc(1, m->names_size + 16);
        if (!kept[k].entries || !kept[k].names || kernel_read(m->symbols, kept[k].entries, m->symbols_size) || kernel_read(m->names, kept[k].names, m->names_size)) return 0;
        kept[k].base = m->base; kept[k].n = m->symbols_size / sizeof(struct entry); kept[k].names_n = m->names_size;
        snprintf(kept[k].lib, sizeof kept[k].lib, "%s", lib);
        kept[k].pid = pid;
    }
    char id[12];
    nid_encode(name, id);
    for (uint64_t i = 0; i < kept[k].n; i++) {
        const struct entry *e = &kept[k].entries[i];
        if (e->value && e->name < kept[k].names_n && !strncmp(kept[k].names + e->name, id, 11)) return kept[k].base + e->value;
    }
    return 0;
}
int memory_map(pid_t pid, struct span *to, int most)
{
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, pid}, count = 0;
    size_t n = 0;
    if (!reachable(pid) || sysctl(mib, 4, NULL, &n, NULL, 0)) return 0;
    n = n * 4 / 3;
    char *map = malloc(n);
    if (map && !sysctl(mib, 4, map, &n, NULL, 0))
        for (char *p = map; p < map + n && count < most;) {
            const struct kinfo_vmentry *e = (const struct kinfo_vmentry *)p;
            if (e->kve_structsize <= 0) break;
            p += e->kve_structsize;
            if (!(e->kve_protection & 1) || e->kve_end - e->kve_start > 0x80000000ULL || e->kve_start < 0x1000000000ULL || e->kve_start >= 0x1100000000ULL) continue;
            to[count++] = (struct span){e->kve_start, e->kve_end};
        }
    free(map);
    return count;
}

/* ---- rest mode: the system says so about 130 ms before it stops the game. Any doubt means awake. */
static struct { intptr_t flag[2]; int open, seen_awake, odd; uint64_t ignore; } rest;
static int system_flags(uint64_t v[2])
{
    for (int i = 0; i < 2; i++) {
        v[i] = 0;
        const int rc = sceKernelPollEventFlag(rest.flag[i], ~0ULL, 2, &v[i]);
        if (rc && !(i == 1 && (uint32_t)rc == 0x80020010u)) return -1; /* busy: no bit is set */
        if (rc) v[i] = 0;
    }
    return 0;
}
int console_awake(void)
{
    static const uint64_t LEAVING = 0x200000 | 0x80000 | 0x40000 | 0x400 | 0x200 | 0x100;
    uint64_t v[2];
    if (!rest.open) rest.open = !sceKernelOpenEventFlag(&rest.flag[0], "SceSystemStateMgrInfo") && !sceKernelOpenEventFlag(&rest.flag[1], "SceSystemStateMgrStatus") ? 1 : -1;
    int awake = 1;
    if (rest.open == 1 && !system_flags(v)) {
        if ((uint16_t)v[0] == 1000 && !(v[1] & LEAVING & ~rest.ignore)) rest.seen_awake = 1;
        else if (rest.seen_awake) awake = 0;
        else if (++rest.odd >= 8) rest.open = -1; /* this firmware speaks another language */
    }
    asleep = !awake;
    return awake;
}
void false_alarm(void)
{
    uint64_t v[2];
    if (rest.open != 1 || system_flags(v)) return;
    if ((uint16_t)v[0] != 1000 || !(v[1] & ~rest.ignore)) rest.open = -1;
    rest.ignore |= v[1];
    asleep = 0;
    say("rest mode announced but the game went on: signal %llx ignored", (unsigned long long)v[1]);
}
