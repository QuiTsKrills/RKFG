/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "picture.h"
/* MihawkGen from the finished pictures alone, for any game; used like fsr.h's functions for the same */
struct any_list;
uint32_t neural_data(const struct picture *, uint8_t *to, uint32_t *offset);
uint32_t neural_finish(const struct picture *, uint8_t *to, uint32_t *offset); /* the tables of the steps after the network, fsr.h */
uint32_t make_neural(const struct picture *, uint32_t *list, int state, int plan, struct any_list *spots);
uint64_t neural_weights(void); /* where its weights go */
uint64_t neural_end(const struct picture *);
