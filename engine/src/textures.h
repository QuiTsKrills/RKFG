/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
struct span { uint64_t from, to; };
/* Reads the game's memory; 0 = fine. */
typedef int (*reader)(void *who, uint64_t at, void *to, uint32_t n);
struct search {
    struct texture found[TEXTURES];
    uint64_t live_depth;                 /* this one has shown a picture: it stays */
    uint64_t near[64]; uint32_t near_n;  /* where the descriptors in use were seen */
    uint64_t bytes;
};
/* near_only: just the places remembered. 1 = vectors were found. */
int find_textures(struct search *, const struct picture *, const struct span *, int spans, int near_only, reader, void *who);
int textures_final(const struct search *);
int textures_fit(const struct search *);
int same_textures(const struct search *, const struct search *);
