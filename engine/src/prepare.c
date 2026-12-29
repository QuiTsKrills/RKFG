/* What has to happen in the first moments of the game: memory put aside, two display buffers added, and the settings
 * that leave the GPU time for the added frames. Addresses are those of version 01.002.001; every byte is compared
 * before it is changed, so any other version stays untouched.
 * SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "engine.h"
#include "../data/buffers.h"
#include <string.h>
#define REGISTER_CALL (GAME + 0x851e0d5) /* the game hands its display buffers to the system */
_Static_assert(sizeof BUFFER_ROUTINE <= 0x300, "buffer routine");

int prepare(pid_t pid)
{
    static const uint8_t HEAP[10] = {0xb8, 0x50, 0x35, 0, 0, 0xbb, 0x80, 0x2d, 0, 0}, CALL[5] = {0xe8, 0x06, 0x98, 0xa4, 0};
    static const uint32_t POOL[10] = {0xc7a3e1, 0xc7a627, 0x148f3b7, 0x64a230e, 0x67a2cf2, 0x8480de4, 0x84811d7, 0x85443a4, 0x8b032ec, 0x8b03968};
    /* Taken from the game's 6.1 GB pool: 64 MB for the two display buffers, 83 for the network, the rest spare. */
    static const uint64_t HAS = 0x185c00000, GETS = 0x185c00000 - 0xA000000;
    static int tries;
    uint8_t b[0x80];
    uint64_t v;
    if (peek(pid, GAME + 0x3e0fb70, b, sizeof HEAP) || (!b[0] && !b[5])) return NOT_YET;
    if (memcmp(b, HEAP, sizeof HEAP)) return OTHER_VERSION;
    if (peek(pid, GAME + 0xe3d1f20, &v, 8)) return NOT_YET;
    if (v) return TOO_LATE;
    if (peek(pid, RECORD, b, sizeof b)) return NOT_YET;
    for (size_t i = 0; i < sizeof b; i++) if (b[i]) return OCCUPIED;
    if (peek(pid, REGISTER_CALL, b, 5)) return NOT_YET;
    if (memcmp(b, CALL, 5)) return OCCUPIED;
    for (int i = 0; i < 10; i++) if (peek(pid, GAME + POOL[i], &v, 8) || v != HAS) return OTHER_VERSION;
    const uint64_t code = code_room(pid, 0x1900); /* not more: the C++ runtime's own tables come before it */
    if (!code || !executable(pid, code, 0x1900)) return ++tries < 1500 ? NOT_YET : NO_ROOM;
    const uint32_t with_hdr = 1;
    const int32_t away = (int32_t)(code - (REGISTER_CALL + 5));
    uint8_t call[5] = {0xe8};
    memcpy(call + 1, &away, 4);
    int bad = poke(pid, code, BUFFER_ROUTINE, sizeof BUFFER_ROUTINE) || peek(pid, code, b, sizeof b) || memcmp(b, BUFFER_ROUTINE, sizeof b) ||
              poke(pid, RECORD + 0x24, &with_hdr, 4);
    int done = 0;
    for (; !bad && done < 10; done++) bad = patch(pid, GAME + POOL[done], &GETS, 8);
    if (!bad) bad = patch(pid, REGISTER_CALL, call, 5);
    if (bad) { /* all or nothing */
        for (int i = 0; i < done; i++) patch(pid, GAME + POOL[i], &HAS, 8);
        patch(pid, REGISTER_CALL, CALL, 5);
        return WRITE_FAILED;
    }
    return PREPARED;
}

struct edit { uint32_t at; uint8_t n, from[18], to[18]; };
static struct edit SCALE[] = {{0x62eadc0, 18, {0xc4,0xe2,0x79,0x18,0x05,0x23,0x0c,0x99,0x03,0xc5,0xf8,0x13,0x87,0x90,0,0,0,0xc3},
                                              {0xb8,0,0,0,0, 0x89,0x87,0x90,0,0,0, 0x89,0x87,0x94,0,0,0, 0xc3}}};
static const struct edit BLUR[] = {{0x4067792, 6, {0x8a,0x80,0x28,0x05,0,0}, {0x30,0xc0,0x90,0x90,0x90,0x90}},
                                   {0x64bbf36, 6, {0x8a,0x80,0x28,0x05,0,0}, {0x30,0xc0,0x90,0x90,0x90,0x90}}};
static const struct edit CLOSING[] = {{0x65742c0, 7, {0x48,0x8d,0x9d,0x54,0xfe,0xff,0xff}, {0x31,0xdb,0xe9,0x49,0x04,0,0}}};
static const struct edit WEATHER[] = {
    {0x14e749f, 4, {0x41,0x8b,0x0c,0x90}, {0x89,0xd1,0x66,0x90}}, {0x14e744d, 3, {0x8d,0x42,0xff}, {0x8d,0x42,0x72}},
    {0x14e7445, 4, {0x41,0x8b,0x04,0x90}, {0x89,0xd0,0x66,0x90}}, {0x14e7439, 5, {0x4c,0x8b,0x44,0xfe,0x08}, {0x0f,0x1f,0x44,0,0}},
    {0x14e7435, 4, {0x41,0x89,0x57,0x08}, {0x0f,0x1f,0x40,0}}, {0x14e742c, 6, {0x44,0x0f,0xb7,0x4c,0xfe,0x10}, {0x41,0xb9,0xb5,0,0,0}},
    {0x14e7421, 9, {0x48,0x8b,0x74,0xd6,0x08,0x48,0x8d,0x3c,0xbf}, {0x6b,0xc0,0x43,0x66,0x0f,0x1f,0x44,0,0}}};
static const struct edit VIGNETTE[] = {{0xa722af, 6, {0x0f,0x85,0xa3,0,0,0}, {0xe9,0xa4,0,0,0,0x90}}, {0xa724cd, 6, {0x0f,0x85,0x30,0x01,0,0}, {0xe9,0x31,0x01,0,0,0x90}}};
static const struct edit SHADOWS[] = {{0x3f74417, 6, {0x8b,0x83,0x64,0x0c,0,0}, {0xb8,1,0,0,0,0x90}},
    {0x3f741b9, 6, {0x8b,0x83,0xa8,0x0d,0,0}, {0x31,0xc0,0x90,0x90,0x90,0x90}}, {0x3f741c5, 6, {0x8b,0x83,0xa4,0x0d,0,0}, {0x31,0xc0,0x90,0x90,0x90,0x90}}};
static const struct edit REFLECTIONS[] = {{0x3f73f11, 7, {0x83,0xbb,0x88,0x0c,0,0,0}, {0x39,0xc0,0x90,0x90,0x90,0x90,0x90}}};
static const struct edit RAYS[] = {{0x3f7444f, 6, {0x8b,0x83,0xbc,0x0c,0,0}, {0x31,0xc0,0x90,0x90,0x90,0x90}}};
static const struct edit RAY_SHADOWS[] = {{0x41bc678, 6, {0x8a,0x88,0x4d,0x05,0,0}, {0xb1,0,0x90,0x90,0x90,0x90}}, {0x2f2e07d, 6, {0x8a,0x8b,0x3c,0x01,0,0}, {0xb1,0,0x90,0x90,0x90,0x90}}};
static const struct edit DISTANCE[] = {{0x3f73f47, 16, {0xc5,0xfa,0x10,0x83,0xe8,0x0c,0,0,0xc5,0xfa,0x11,0x05,0xb1,0x29,0x82,0x09},
                                                      {0xb8,0x33,0x33,0x33,0x3f, 0xc5,0xf9,0x6e,0xc0, 0x89,0x05,0xb2,0x29,0x82,0x09, 0x90}}}; /* 0.7 */
#define GROUP(name, e) {name, e, sizeof e / sizeof *e}
static const struct { const char *name; const struct edit *e; int n; } ALL[] = {
    GROUP("render scale", SCALE), GROUP("motion blur off", BLUR), GROUP("fault on closing", CLOSING), GROUP("weather", WEATHER), GROUP("vignette off", VIGNETTE),
    GROUP("lighter shadows and fog", SHADOWS), GROUP("lighter reflections", REFLECTIONS), GROUP("lighter ray tracing", RAYS),
    GROUP("ray traced shadows off", RAY_SHADOWS), GROUP("draw distance 70%", DISTANCE)};

static void scale_to(int percent) { const float f = percent / 100.0f; memcpy(SCALE[0].to + 1, &f, 4); }
/* 1 written, 0 it is so already, -1 other bytes, -2 failed */
static int edit(pid_t pid, const struct edit *e, int n)
{
    int fresh = 1, done = 1;
    uint8_t b[18];
    for (int i = 0; i < n; i++) {
        if (peek(pid, GAME + e[i].at, b, e[i].n)) return -2;
        if (memcmp(b, e[i].from, e[i].n)) fresh = 0;
        if (memcmp(b, e[i].to, e[i].n)) done = 0;
    }
    if (done) return 0;
    if (!fresh) return -1;
    for (int i = 0; i < n; i++)
        if (patch(pid, GAME + e[i].at, e[i].to, e[i].n)) {
            while (i >= 0) { patch(pid, GAME + e[i].at, e[i].from, e[i].n); i--; }
            return -2;
        }
    return 1;
}
void prepare_picture(pid_t pid, int percent)
{
    static const char *const RESULT[] = {"failed", "left: another mod changed it", "was there", "done"};
    scale_to(percent);
    for (size_t i = 0; i < sizeof ALL / sizeof *ALL; i++) say("  %s: %s", ALL[i].name, RESULT[edit(pid, ALL[i].e, ALL[i].n) + 2]);
}
/* The game stops writing its frame step, and the step becomes tiny: the display and our own floor set the pace. */
int lift_limit(pid_t pid)
{
    static const struct edit LIMIT[] = {{0x41ec831, 8, {0xc5,0xfa,0x11,0x05,0x67,0xec,0x9b,0x06}, {0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
                                        {0x3f73ef3, 8, {0xc5,0xfa,0x11,0x05,0xa5,0x75,0xc3,0x06}, {0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90}},
                                        {0xabab4a0, 4, {0x89,0x88,0x08,0x3d}, {0x3e,0xc3,0xae,0x39}}};
    const int r = edit(pid, LIMIT, 3);
    say("  30 FPS limit off: %s", r >= 0 ? "done" : "failed");
    return r >= 0;
}
/* The network needs this scale and no blur. Another mod may have undone them while the game runs. */
void keep_picture(pid_t pid, int percent)
{
    uint8_t b[18];
    scale_to(percent);
    const int scale = !peek(pid, GAME + SCALE[0].at, b, 18) && memcmp(b, SCALE[0].to, 18) && (!memcmp(b, SCALE[0].from, 18) || (b[0] == 0xb8 && !memcmp(b + 5, SCALE[0].to + 5, 13)));
    int blur = 0;
    for (int i = 0; i < 2; i++) blur |= !peek(pid, GAME + BLUR[i].at, b, 6) && !memcmp(b, BLUR[i].from, 6);
    if (!scale && !blur) return;
    hold(pid, 1);
    if (scale) patch(pid, GAME + SCALE[0].at, SCALE[0].to, 18);
    for (int i = 0; blur && i < 2; i++) edit(pid, &BLUR[i], 1);
    hold(pid, 0);
    say("another mod changed the %s: put back", scale ? "render scale" : "motion blur");
}
