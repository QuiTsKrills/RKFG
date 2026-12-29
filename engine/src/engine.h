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
void any_session(pid_t); /* any.c: a game RKFG knows nothing of */
/* What RKFG asks for (file "switch"), read twice a second */
struct wish {
    int on, percent;
    int fixes;   /* for the picture guard: 1 subtitles, 2 screen edges, 4 moving text, 16 not around the car, 32 not everywhere */
    int current; /* RKFG still ships this very engine */
    int queue;   /* flips that may wait for the screen with one added frame */
    int fsr;     /* 0 MihawkGen, 1 FSR 3.1, 2 LSFG 4 with the user's own file */
    int adaptive; /* follows target; else always one added frame */
    int force;   /* games in general: a 120 Hz output from the start */
    int target;  /* 60, 90 or 120 FPS on the screen */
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
uint64_t code_room(pid_t, size_t);                       /* the end of the game's unwind tables */
uint64_t symbol(pid_t, const char *lib, const char *name);
int console_awake(void);
void false_alarm(void);
struct span;
int memory_map(pid_t, struct span *, int most); /* where GPU descriptors can lie */

/* prepare.c */
#define RECORD (GAME + 0xE7C6F80) /* where the buffer routine keeps its notes */
enum { NOT_YET = 0, PREPARED = 1, TOO_LATE = -1, OTHER_VERSION = -2, OCCUPIED = -3, NO_ROOM = -4, WRITE_FAILED = -5 };
int prepare(pid_t);        /* call with the game held, until it is not NOT_YET */
void prepare_picture(pid_t, int percent);
int lift_limit(pid_t); /* 1 = the game may run faster than 30 FPS */
void keep_picture(pid_t, int percent); /* puts back what another mod changed */
