/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "shared.h"
#include <stddef.h>
#include <sys/types.h>
#ifndef DIR
#define DIR "/data/rkfg/fg"
#endif
#ifndef LSFG_FILE
#define LSFG_FILE "/data/rkfg/lsfg/lsfg4.bin"
#endif
enum phase { WAITING = 1, STARTING, LOADING, RUNNING, HOME, PAUSED, FAILED, LATE, CLOSED, FAST };
void allow_120(int on); /* refresh.c: for the games that start after it */
void any_session(pid_t); /* any.c: from its first moment to its end */
/* What RKFG asks for (file "switch"), read twice a second */
struct wish {
    int on, percent; /* of the render size, 0 = as the game wants */
    int current; /* RKFG still ships this very engine */
    int queue;   /* pictures of the game that may wait for the screen */
    int fsr;     /* 0 MihawkGen, 1 FSR 3.1, 2 LSFG 4 with the user's own file */
    int force;   /* a 120 Hz output also for games that do not say they can */
    int most;    /* pictures for each frame of the game, itself included: 2 to 4. With a goal, at most so many */
    int goal;    /* 0: always `most` pictures. Else the pictures a second that are to be shown: 60, 90 or 120 */
    int blur;    /* motion blur over all that is shown: 0 none, 1 to 3 */
    int guard;   /* how strictly added pictures are checked, 0 to 100 */
};
extern struct wish wish;

/* system.c */
void say(const char *, ...) __attribute__((format(printf, 1, 2)));
void report(enum phase, const char *why); /* for RKFG; written once a second by its own thread */
void lowest(int fps); /* what the game does by itself: a target below makes no sense */
void rates(unsigned game10, unsigned added10, int user);
void start_reports(void);
void end_reports(void);
double now(void);
void nap(unsigned ms);
pid_t find_game(void);
enum life { ALIVE, STOPPED, GONE };
enum life game_life(pid_t);
int hold(pid_t, int on);
int peek(pid_t, uint64_t at, void *, size_t);
int poke(pid_t, uint64_t at, const void *, size_t);      /* data; 0 = fine */
int patch(pid_t, uint64_t at, const void *, size_t);     /* code, checked by reading it back */
int executable(pid_t, uint64_t at, size_t);              /* 1 = proven */
/* room: the end of its unwind tables, or 0. The rest: its import tables, in the kernel's memory */
struct module_info { uint64_t base, size, text, data, data_size, virtual_base, room, symbols, symbols_size, names, names_size, jumps[2], jumps_size[2]; char path[256]; };
int modules(pid_t, struct module_info *, int most);
int kernel_read(uint64_t at, void *, size_t);
extern char game_title[16];
uint64_t code_room(pid_t, const struct module_info *, size_t); /* where nothing is: behind its constants, or the end of its unwind tables; else 0 */
uint64_t symbol(pid_t, const char *lib, const char *name);
int console_awake(void);
void false_alarm(void);
