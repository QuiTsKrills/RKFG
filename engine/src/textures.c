/* Finds the game's motion vectors, depth and HUD layer by their GPU descriptors, which lie all over its memory: the
 * texture in use is the one mentioned most. SPDX-License-Identifier: GPL-3.0-or-later. Credits: THIRD_PARTY_NOTICES.txt. */
#include "textures.h"
#include <stdlib.h>
#include <string.h>
#define PIECE 0x100000u
#define USUAL_DEPTH 0x105e820000ULL /* where the depth of the 3D scene is; the other candidate belongs to the menu */
struct candidate { struct texture t; uint32_t format; };

int textures_final(const struct search *s) { return s->found[VECTORS].at && s->found[DEPTH].at && s->found[VECTORS].count >= 30 && s->found[DEPTH].count >= 60; }
int textures_fit(const struct search *s) { return s->found[VECTORS].w <= 2304 && s->found[VECTORS].h <= 1312; }
int same_textures(const struct search *a, const struct search *b)
{
    for (int i = 0; i < TEXTURES; i++)
        if (a->found[i].at != b->found[i].at || (a->found[i].at && memcmp(a->found[i].words, b->found[i].words, sizeof a->found[i].words))) return 0;
    return 1;
}
static int same_size(const struct texture *a, const struct texture *b) { return a->w == b->w && a->h == b->h; }
int find_textures(struct search *s, const struct picture *p, const struct span *spans, int n, int near_only, reader read, void *who)
{
    enum { MOST = 256, PLACES = 8192 };
    static struct candidate c[MOST];
    static struct { uint64_t piece; int which; } place[PLACES];
    static uint8_t buffer[PIECE];
    int nc = 0, np = 0;
    s->bytes = 0;
    for (int r = 0; r < n; r++)
        for (uint64_t at = spans[r].from; at < spans[r].to; at += PIECE) {
            const uint32_t size = spans[r].to - at < PIECE ? (uint32_t)(spans[r].to - at) : PIECE;
            if (near_only) {
                uint32_t i = 0;
                while (i < s->near_n && !(at + 0x2000000 > s->near[i] && at < s->near[i] + 0x2000000)) i++;
                if (i == s->near_n) continue;
            }
            if (read(who, at, buffer, size)) break;
            s->bytes += size;
            const uint32_t *w = (const uint32_t *)buffer;
            for (uint32_t i = 0; i + 8 <= size / 4; i++, w++) {
                if (w[3] >> 28 != 9) continue;
                const uint32_t format = w[1] >> 20 & 0x1ff, tile = w[3] >> 20 & 0x1f;
                if (!((format == 29 && tile == 27) || (format == 22 && tile == 24) || (format == 56 && tile == 27))) continue;
                const uint32_t wide = ((w[2] & 0x3fff) << 2 | w[1] >> 30) + 1, high = (w[2] >> 14 & 0x3fff) + 1;
                const long off = (long)wide * 9 - (long)high * 16;
                if (wide < 1280 || high < 720 || wide > 3840 || high > 2160 || labs(off) > (long)wide / 8) continue;
                const uint64_t base = (uint64_t)w[0] << 8 | (uint64_t)(w[1] & 0xff) << 40, meta = (uint64_t)(w[7] & 0xffffff) << 16;
                if (w[6] & 0xff00ffffu || (w[7] && (w[7] & 0xff000000u || meta <= base || meta - base > 0x10000000ULL))) continue;
                int j = 0;
                while (j < nc && !(c[j].t.at == base && c[j].format == format)) j++;
                if (j == MOST) continue;
                if (j == nc) {
                    c[nc].format = format;
                    c[nc].t = (struct texture){base, wide, high, 0, {0}};
                    memcpy(c[nc++].t.words, w, 32);
                } else if (w[6] & 0x100000u && !(c[j].t.words[6] & 0x100000u)) {
                    memcpy(c[j].t.words, w, 32); /* two kinds of descriptor exist; this is the one to sample with */
                }
                c[j].t.count++;
                int q = np - 1;
                while (q >= 0 && place[q].piece == at && place[q].which != j) q--;
                if ((q < 0 || place[q].piece != at) && np < PLACES) { place[np].piece = at; place[np++].which = j; }
            }
        }
    const struct texture old_vectors = s->found[VECTORS], old_depth = s->found[DEPTH], old_hud = s->found[HUD];
    int v = -1, d = -1, other = -1, hud = -1;
    for (int j = 0; j < nc; j++) {
        if (c[j].format != 29) continue;
        if (old_vectors.at && c[j].t.at == old_vectors.at && c[j].t.count >= 20) { v = j; break; }
        if (v < 0 || c[j].t.count > c[v].t.count) v = j;
    }
    int rank = -1;
    for (int j = 0; v >= 0 && j < nc; j++) { /* depth has the vectors' size; known good ones go first */
        if (c[j].format != 22 || !same_size(&c[j].t, &c[v].t)) continue;
        const uint64_t at = c[j].t.at;
        const int r = s->live_depth && at == s->live_depth && c[j].t.count >= 3 ? 3 : at == USUAL_DEPTH && c[j].t.count >= 3 ? 2
                    : old_depth.at && at == old_depth.at && c[j].t.count >= 20 ? 1 : 0;
        if (r > rank || (r == rank && c[j].t.count > c[d].t.count)) { rank = r; d = j; }
    }
    for (int j = 0; d >= 0 && j < nc; j++)
        if (c[j].format == 22 && c[j].t.at != c[d].t.at && c[j].t.count >= 20 && same_size(&c[j].t, &c[d].t) && (other < 0 || c[j].t.count > c[other].t.count)) other = j;
    for (int j = 0; j < nc; j++) {
        if (c[j].format != 56 || c[j].t.w != 3840 || c[j].t.h != 2160) continue;
        if (c[j].t.at == p->game[0] || c[j].t.at == p->game[1] || c[j].t.at == p->extra) continue;
        if (old_hud.at && c[j].t.at == old_hud.at) { hud = j; break; }
        if (hud < 0 || c[j].t.count > c[hud].t.count) hud = j;
    }
    memset(s->found, 0, sizeof s->found);
    if (v >= 0) s->found[VECTORS] = c[v].t;
    if (d >= 0) s->found[DEPTH] = c[d].t;
    if (hud >= 0) s->found[HUD] = c[hud].t;
    if (other >= 0) s->found[OTHER_DEPTH] = c[other].t;
    if (!near_only && textures_final(s)) {
        s->near_n = 0;
        for (int q = 0; q < np && s->near_n < 64; q++) {
            const int j = place[q].which;
            if (j != v && j != d && j != hud && j != other) continue;
            if (s->near_n && place[q].piece < s->near[s->near_n - 1] + 0x1000000) continue; /* one entry reaches 32 MB either way */
            s->near[s->near_n++] = place[q].piece;
        }
    }
    return v >= 0;
}
