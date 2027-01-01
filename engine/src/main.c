/* RKFG's frame generation engine for one run of a game: waits for it to open, then any.c takes over until the game closes. RKFG starts
 * the next one. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static pid_t game;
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
        any_session(game);
        say("the game closed after %.0f s", now() - t);
    }
    report(CLOSED, NULL);
    end_reports();
    return 0;
}
