/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
enum { OFF_FSR_CODE = 0x100000, OFF_FSR_TABLES = 0x120000, OFF_FSR_DATA = 0x150000, FSR_PASSES = 48, FSR_KINDS = 4, FSR_BLOCK = 64,
       OFF_FSR_TAGS = OFF_FSR_DATA + 0x100, OFF_FSR_ZERO = OFF_FSR_DATA + 0x800, OFF_FSR_BLOCKS = 0x158000 };
/* tables and blocks for all lists, `to` standing for OFF_FSR_TABLES and `blocks` for OFF_FSR_BLOCKS */
struct fsr_out { uint8_t *tables, *blocks; };
enum { FSR_TABLES_SIZE = FSR_KINDS * FSR_PASSES * TABLE, FSR_BLOCKS_SIZE = FSR_KINDS * FSR_PASSES * FSR_BLOCK };
/* added: 1 or 2. number: where in the list the frame's number goes, twice (at + 5 and at + 12) */
uint32_t make_fsr(const struct picture *, uint32_t *list, struct fsr_out *, int buffer, int added, uint32_t *number);
void fsr_start(uint32_t tags[256]);
/* From the finished pictures alone, for any game (picture.plain): the added frames of a plan (any.h), 0 = there are too few pictures for
 * it. fsr_any_data comes first: tables and blocks, to be put at *offset. The buffer and the one before it are chosen in the hook, by
 * moving the table addresses noted in spots. */
struct any_list;
enum { FSR_ANY_DATA = 0x60000 };
uint32_t fsr_any_data(const struct picture *, uint8_t *to, uint32_t *offset);
uint32_t make_fsr_any(const struct picture *, uint32_t *list, int state, int plan, struct any_list *spots);
uint64_t fsr_any_end(const struct picture *);
uint64_t fsr_end(void);
uint64_t fsr_small(void); /* bytes from OFF_IMAGES that start empty */
