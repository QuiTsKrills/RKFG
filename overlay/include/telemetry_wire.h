/*
 * text-row packet (telemetry -> ShellUI renderer)
 *
 * Derived from Common FPS for PS5 / ps5-dualsense-overlay (GPL-3.0-or-later):
 *   Copyright (C) 2026 porhe911, khalifa007 (SimpleFPS), erickdavestech
 * Additions Copyright (C) 2026 X1NONs.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * One UDP datagram to 127.0.0.1:39028 (the port the ShellUI renderer already
 * binds). Plain C so the telemetry and the C++ renderer share it.
 */
#ifndef OVL_WIRE_H
#define OVL_WIRE_H

#include <stddef.h>
#include <stdint.h>

#include "overlay_style.h"

#define OVL_WIRE_MAGIC   0x52414250u   /* bytes 'P','B','A','R' (little endian) */
#define OVL_WIRE_VERSION 8u
#define OVL_WIRE_PORT    39028u
#define OVL_CONTROL_PORT     39029u   /* ShellUI -> controller debug/control events */
#define OVL_ROWS         15
#define OVL_ROW_LEN      96            /* incl. NUL */
#define OVL_CORNER_TL    0             /* top-left */
#define OVL_CORNER_TR    1             /* top-right */
#define OVL_CORNER_BL    2             /* bottom-left */
#define OVL_CORNER_BR    3             /* bottom-right */
#define OVL_WIRE_BYTES   1489u
#define OVL_WIRE_FLAG_TEXT_SHADOW       0x01u
#define OVL_WIRE_FLAG_TOUCHPAD_TOGGLE   0x02u
#define OVL_WIRE_FLAG_OVERLAY_ENABLED   0x04u
#define OVL_WIRE_FLAG_HORIZONTAL        0x08u
/* Horizontal spacing: 00 = medium, 01 = short, 10 = long, 11 = invalid. */
#define OVL_WIRE_FLAG_HORIZONTAL_GAP_MASK  0x30u
#define OVL_WIRE_FLAG_HORIZONTAL_GAP_SHORT 0x10u
#define OVL_WIRE_FLAG_HORIZONTAL_GAP_LONG  0x20u
/* Horizontal alignment: 00 = center, 01 = left, 10 = right, 11 = invalid. */
#define OVL_WIRE_FLAG_HORIZONTAL_ALIGN_MASK  0xC0u
#define OVL_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT  0x40u
#define OVL_WIRE_FLAG_HORIZONTAL_ALIGN_RIGHT 0x80u
#define OVL_WIRE_KNOWN_FLAGS (OVL_WIRE_FLAG_TEXT_SHADOW | OVL_WIRE_FLAG_TOUCHPAD_TOGGLE | OVL_WIRE_FLAG_OVERLAY_ENABLED | OVL_WIRE_FLAG_HORIZONTAL | OVL_WIRE_FLAG_HORIZONTAL_GAP_MASK | OVL_WIRE_FLAG_HORIZONTAL_ALIGN_MASK)

#pragma pack(push, 1)
typedef struct ovl_wire {
    uint32_t magic;
    uint16_t version;
    uint16_t size;                 /* == sizeof(ovl_wire_t) */
    uint64_t sequence;             /* non-zero */
    uint8_t  corner;               /* OVL_CORNER_TL / TR / BL / BR */
    uint8_t  rows;                 /* 1..OVL_ROWS used rows */
    uint8_t  flags;                /* OVL_WIRE_FLAG_* */
    uint8_t  background_enabled;   /* 0 = off, 1 = shared black panel */
    uint8_t  background_opacity;   /* 0..100 percent */
    uint8_t  layout;               /* OVL_LAYOUT_*: text, grid or PC card */
    uint8_t  spacing;              /* OVL_SPACING_*: stacked row distance */
    uint16_t font_size;            /* px, 10..96 */
    float    margin_x, margin_y;   /* px from the chosen corner */
    float    r, g, b, a;           /* text colour 0..1 */
    char     text[OVL_ROWS][OVL_ROW_LEN];
} ovl_wire_t;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(ovl_wire_t) == OVL_WIRE_BYTES, "ovl_wire_t layout changed");
#else
typedef char ovl_wire_size_check[(sizeof(ovl_wire_t) == OVL_WIRE_BYTES) ? 1 : -1];
#endif

/* Returns 1 if the datagram is a well-formed packet. NaN fields fail every
 * range check on purpose. Text rows are NOT checked here: receivers must force
 * NUL-termination and strip control characters themselves. */
static inline int ovl_wire_valid(const ovl_wire_t *p, size_t len)
{
    if (!p || len != sizeof(ovl_wire_t)) return 0;
    if (p->magic != OVL_WIRE_MAGIC || p->version != OVL_WIRE_VERSION) return 0;
    if (p->size != sizeof(ovl_wire_t) || p->sequence == 0) return 0;
    if (p->rows < 1 || p->rows > OVL_ROWS) return 0;
    if (p->flags & (uint8_t)~OVL_WIRE_KNOWN_FLAGS) return 0;
    if ((p->flags & OVL_WIRE_FLAG_HORIZONTAL_GAP_MASK) ==
        OVL_WIRE_FLAG_HORIZONTAL_GAP_MASK) return 0;
    if ((p->flags & OVL_WIRE_FLAG_HORIZONTAL_ALIGN_MASK) ==
        OVL_WIRE_FLAG_HORIZONTAL_ALIGN_MASK) return 0;
    if (!(p->flags & OVL_WIRE_FLAG_HORIZONTAL) &&
        (p->flags & (OVL_WIRE_FLAG_HORIZONTAL_GAP_MASK |
                     OVL_WIRE_FLAG_HORIZONTAL_ALIGN_MASK))) return 0;
    if (p->background_enabled > 1 || p->background_opacity > 100) return 0;
    if (p->layout > OVL_LAYOUT_MAX || p->spacing > OVL_SPACING_MAX) return 0;
    /* Table layouts are vertical cards: horizontal bars only exist as text. */
    if (p->layout != OVL_LAYOUT_TEXT && (p->flags & OVL_WIRE_FLAG_HORIZONTAL)) return 0;
    if (p->corner > OVL_CORNER_BR) return 0;
    if (p->font_size < 10 || p->font_size > 96) return 0;
    if (!(p->margin_x >= 0.0f && p->margin_x <= 1800.0f)) return 0;
    if (!(p->margin_y >= 0.0f && p->margin_y <= 1000.0f)) return 0;
    if (!(p->r >= 0.0f && p->r <= 1.0f && p->g >= 0.0f && p->g <= 1.0f &&
          p->b >= 0.0f && p->b <= 1.0f && p->a >= 0.0f && p->a <= 1.0f)) return 0;
    return 1;
}

#endif /* OVL_WIRE_H */
