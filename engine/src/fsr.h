/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
enum { OFF_FSR_CODE = 0x100000, FSR_ROOM = 0x20000, OFF_FSR_DATA = 0x150000, FSR_BLOCK = 64 };
/* Where the motion comes from: FSR's own search, or another generator's pictures of it, one set for each of its two states */
enum { OWN_FLOW, NET_FLOW, TWO_FLOWS };
struct motion { int kind; uint32_t start /* free for our images from there */, code /* where the programs are */; struct { uint32_t offset, w, h, format; } image[2][2]; float unit; };
/* From the finished pictures alone, for any game (picture.plain): the added frames of a plan (any.h), 0 = there are too few pictures for
 * it. fsr_any_data comes first: tables and blocks, to be put at *offset. The buffer and the one before it are chosen in the hook, by
 * moving the table addresses noted in spots. */
struct any_list;
enum { FSR_ANY_DATA = 0x150000 };
uint32_t fsr_any_data(const struct picture *, uint8_t *to, uint32_t *offset); /* with FSR's own search */
uint32_t finish_data(const struct picture *, const struct motion *, uint8_t *to, uint32_t *offset); /* with another's */
uint32_t make_fsr_any(const struct picture *, uint32_t *list, int state, int plan, struct any_list *spots);
uint64_t fsr_any_end(const struct picture *);
uint64_t finish_end(const struct picture *, const struct motion *);
/* What another generator puts into its lists: first the new picture made small, which can run next to its own first steps; then, after
 * its motion is there, the added pictures. 0 = no room for the notes. */
uint32_t *finish_first(const struct picture *, const uint32_t *list, uint32_t *w, int state, struct any_list *spots);
uint32_t *finish_rest(const struct picture *, const uint32_t *list, uint32_t *w, uint32_t *value, int state, int plan, struct any_list *spots);
uint32_t *finish_start(const struct picture *, const uint32_t *list, uint32_t *w, uint32_t *value, int state, int plan, int scratch, struct any_list *spots); /* right after list_begin */
uint32_t finish_used(void); /* where 32 by 32 squares are, 256 bytes to a row */
/* added pictures plus the copy of the game's, if there are enough pictures for one */
int copies_too(const struct picture *, int plan);
