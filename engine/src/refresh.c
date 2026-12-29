/* SPDX-License-Identifier: GPL-3.0-or-later
 * Lets games use a 120 Hz output. The system refuses it to a game whose data does not say that it can (0x80290016). It looks that
 * data up when a game starts; the call that does so is led through a few instructions that add the mark. Place and offset are from
 * ps5-force-120hz and ps-patch-system (Apache-2.0). Nothing on the disk changes, a restart of the console undoes it. */
#include "engine.h"
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <stdlib.h>
#include <string.h>
#include <ps5/kernel.h>

enum { PIECE = 0x10000, AT_MARK = 45, STUB = 47 };
/* int look_up(const char *title, x, y, void *info): the original, then "high refresh rate" in info for PS5 games */
static void build(uint8_t p[STUB], uint64_t at, uint64_t original, int on)
{
    static const uint8_t CODE[STUB] = {
        0x57, 0x51, 0x48, 0x83, 0xEC, 0x08,         /* push rdi; push rcx; sub rsp, 8 */
        0xE8, 0, 0, 0, 0,                           /* call original */
        0x48, 0x83, 0xC4, 0x08, 0x59, 0x5F,         /* add rsp, 8; pop rcx; pop rdi */
        0x85, 0xC0, 0x78, 0x19,                     /* test eax, eax; js end */
        0x48, 0x85, 0xC9, 0x74, 0x14,               /* test rcx, rcx; jz end */
        0x48, 0x85, 0xFF, 0x74, 0x0F,               /* test rdi, rdi; jz end */
        0x81, 0x3F, 'P', 'P', 'S', 'A', 0x75, 0x07, /* cmp dword [rdi], "PPSA"; jne end */
        0x80, 0x89, 0xFC, 0x01, 0, 0, 0,            /* or byte [rcx + 0x1fc], mark */
        0xC3};
    memcpy(p, CODE, STUB);
    const int32_t to = (int32_t)(int64_t)(original - (at + 11));
    memcpy(p + 7, &to, 4);
    p[AT_MARK] = on ? 0x40 : 0;
}
static int find_shell(void)
{
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}, pid = -1;
    size_t n = 0;
    if (sysctl(mib, 4, NULL, &n, NULL, 0)) return -1;
    n += 65536;
    char *list = malloc(n);
    if (list && !sysctl(mib, 4, list, &n, NULL, 0))
        for (char *p = list; p < list + n;) {
            const struct kinfo_proc *k = (const struct kinfo_proc *)p;
            if (k->ki_structsize <= 0) break;
            p += k->ki_structsize;
            if (!strcmp(k->ki_comm, "SceShellCore")) { pid = k->ki_pid; break; }
        }
    free(list);
    return pid;
}
/* mov rdx, [r13 + 16]; mov rdi, [rbp + ..]; (12.xx: mov rcx, [rbp + ..];) lea rsi, [rbp + ..]; (11.xx: mov rcx, r12;) call; mov r14d, eax */
static const int16_t FORMS[2][30] = {
    {0x49, 0x8B, 0x55, 0x10, 0x48, 0x8B, 0xBD, -1, -1, -1, -1, 0x48, 0x8B, 0x8D, -1, -1, -1, -1, 0x48, 0x8D, 0x75, -1, 0xE8, -1, -1, -1, -1, 0x41, 0x89, 0xC6},
    {0x49, 0x8B, 0x55, 0x10, 0x48, 0x8B, 0xBD, -1, -1, -1, -1, 0x48, 0x8D, 0x75, -1, 0x4C, 0x89, 0xE1, 0xE8, -1, -1, -1, -1, 0x41, 0x89, 0xC6}};
static const int LENGTH[2] = {30, 26}, CALL[2] = {22, 18};
/* The address of the call; 0 unless there is exactly one such place */
static uint64_t find_call(pid_t pid, const struct module_info *m)
{
    static uint8_t b[PIECE + 32];
    uint64_t found = 0;
    int count = 0;
    for (uint64_t at = 0; at + 32 < m->size; at += PIECE) {
        const size_t n = m->size - at < sizeof b ? (size_t)(m->size - at) : sizeof b;
        if (peek(pid, m->base + at, b, n)) continue;
        for (size_t i = 0; i < PIECE && i + 30 <= n; i++)
            for (int f = 0; f < 2 && b[i] == 0x49; f++) {
                int k = 0;
                while (k < LENGTH[f] && (FORMS[f][k] < 0 || FORMS[f][k] == b[i + (size_t)k])) k++;
                if (k == LENGTH[f]) { found = m->base + at + i + (uint64_t)CALL[f]; count++; }
            }
    }
    if (count != 1) say("120 Hz for every game: %d places fit", count);
    return count == 1 ? found : 0;
}
/* To be called before a game starts. The place is looked for once; later only the mark is changed. */
void allow_120(int on)
{
    static struct module_info m[4];
    static uint64_t stub;
    static int given_up, state = -1;
    if (given_up || state == on || (!on && !stub && state < 0)) return;
    const unsigned version = kernel_get_fw_version() >> 16;
    const pid_t shell = find_shell();
    given_up = 1;
    if (version < 0x1100 || version > 0x1270) { say("120 Hz for every game: not known on firmware %x", version); return; }
    if (shell <= 0) { say("120 Hz for every game: no shell process"); return; }
    uint8_t code[STUB], there[STUB];
    if (!stub) {
        const int n = hold(shell, 1) ? modules(shell, m, 4) : 0;
        hold(shell, 0);
        int i = 0;
        while (i < n && !strstr(m[i].path, "SceShellCore")) i++;
        if (i == n) { say("120 Hz for every game: %d modules, none is the shell", n); return; }
        const uint64_t call = find_call(shell, &m[i]), end = m[i].base + m[i].size;
        int32_t to;
        if (!call || peek(shell, call + 1, &to, 4)) return;
        const uint64_t target = call + 5 + (uint64_t)(int64_t)to, room = (m[i].room - 0x40 - STUB) & ~15ULL;
        if (target < m[i].base || target + STUB > end || peek(shell, target, there, STUB)) { say("120 Hz for every game: the call leads outside"); return; }
        int32_t inner;
        memcpy(&inner, there + 7, 4);
        build(code, target, target + 11 + (uint64_t)(int64_t)inner, there[AT_MARK] != 0);
        if (!memcmp(code, there, STUB)) stub = target; /* from an earlier start of RKFG */
        else if (there[0] != 0x55) { say("120 Hz for every game: something else is there already (%02x)", there[0]); return; }
        else {
            if (!m[i].room || !executable(shell, room, STUB)) { say("120 Hz for every game: no room"); return; }
            build(code, room, target, on);
            to = (int32_t)(int64_t)(room - (call + 5));
            const int bad = !hold(shell, 1) || patch(shell, room, code, STUB) || patch(shell, call + 1, &to, 4);
            hold(shell, 0);
            if (bad) { say("120 Hz for every game: not written"); return; }
            stub = room;
        }
    }
    const uint8_t mark = on ? 0x40 : 0;
    if (patch(shell, stub + AT_MARK, &mark, 1)) { say("120 Hz for every game: the mark was not written"); return; }
    given_up = 0;
    state = on;
    say("120 Hz for every game: %s", on ? "allowed" : "as the games say");
}
