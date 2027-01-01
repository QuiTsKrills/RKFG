/*
 * overlay layouts, cell styles and value thresholds
 * Copyright (C) 2026 X1NONs
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Shared by the telemetry controller (C) and the ShellUI renderer
 * (C++). Plain C, header only.
 *
 * Text layouts (classic, compact) send free-form rows. Table layouts (grid, PC)
 * send rows made of cells separated by OVL_CELL_SEP. A cell may start with
 * one style byte (OVL_ST_*) that tells the renderer how to colour, size and
 * align it; the renderer never has to parse the reading itself.
 */
#ifndef OVL_OVERLAY_STYLE_H
#define OVL_OVERLAY_STYLE_H

#include <stddef.h>
#include <stdint.h>

/* Which presentation the renderer should use. */
#define OVL_LAYOUT_TEXT 0u   /* classic / compact: free text rows           */
#define OVL_LAYOUT_GRID 1u   /* aligned columns, dim labels                 */
#define OVL_LAYOUT_PC   2u   /* PC-style card: coloured values, big FPS     */
#define OVL_LAYOUT_MAX  2u

/* Distance between stacked rows (text layouts). */
#define OVL_SPACING_TIGHT  0u
#define OVL_SPACING_NORMAL 1u
#define OVL_SPACING_LOOSE  2u
#define OVL_SPACING_MAX    2u

#define OVL_CELL_SEP '\t'

/* Style bytes. They sit in the C0 control range so they can never collide with
 * printable reading text. */
#define OVL_ST_LABEL     0x11   /* dim label                                */
#define OVL_ST_VALUE     0x12   /* neutral value                            */
#define OVL_ST_GOOD      0x13   /* value in the healthy colour              */
#define OVL_ST_WARN      0x14   /* value in the warning colour              */
#define OVL_ST_HOT       0x15   /* value in the critical colour             */
#define OVL_ST_CPU       0x16   /* category labels, each with its own hue   */
#define OVL_ST_GPU       0x17
#define OVL_ST_MEM       0x18
#define OVL_ST_SYS       0x19
#define OVL_ST_FRAME     0x1A   /* FPS label                                */
#define OVL_ST_BIG_VALUE 0x1B   /* large number, neutral                    */
#define OVL_ST_BIG_GOOD  0x1C   /* large number, healthy                    */
#define OVL_ST_BIG_WARN  0x1D   /* large number, warning                    */
#define OVL_ST_BIG_HOT   0x1E   /* large number, critical                   */
#define OVL_ST_UNIT      0x1F   /* secondary text, dim                      */
#define OVL_STYLE_FIRST  0x11
#define OVL_STYLE_LAST   0x1F

static inline int ovl_is_style_byte(unsigned char c)
{
    return c >= OVL_STYLE_FIRST && c <= OVL_STYLE_LAST;
}

static inline int ovl_style_is_big(unsigned char s)
{
    return s >= OVL_ST_BIG_VALUE && s <= OVL_ST_BIG_HOT;
}

/* Labels are dim or category coloured; everything else is a reading. */
static inline int ovl_style_is_label(unsigned char s)
{
    return s == OVL_ST_LABEL || (s >= OVL_ST_CPU && s <= OVL_ST_FRAME);
}

/* ------------------------------------------------------------ thresholds */
#define OVL_LEVEL_GOOD 0
#define OVL_LEVEL_WARN 1
#define OVL_LEVEL_HOT  2

/* Busy-ness in percent: CPU load, fan duty, VRAM. Lower is healthier. */
static inline int ovl_level_load(double pct)
{
    return pct < 70.0 ? OVL_LEVEL_GOOD : pct < 90.0 ? OVL_LEVEL_WARN : OVL_LEVEL_HOT;
}

/* APU / SoC temperature in degrees C. Normal gaming load sits in the 60s and
 * low 70s, so amber only starts where it is worth noticing. */
static inline int ovl_level_temp(int celsius)
{
    return celsius < 75 ? OVL_LEVEL_GOOD : celsius < 90 ? OVL_LEVEL_WARN : OVL_LEVEL_HOT;
}

/* M.2 SSD temperatures run lower, so the bands are tighter. */
static inline int ovl_level_ssd_temp(int celsius)
{
    return celsius < 55 ? OVL_LEVEL_GOOD : celsius < 70 ? OVL_LEVEL_WARN : OVL_LEVEL_HOT;
}

/* Frame rate: higher is healthier. */
static inline int ovl_level_fps(double fps)
{
    return fps >= 55.0 ? OVL_LEVEL_GOOD : fps >= 30.0 ? OVL_LEVEL_WARN : OVL_LEVEL_HOT;
}

static inline unsigned char ovl_style_for_level(int level, int big)
{
    if (big)
        return (unsigned char)(level == OVL_LEVEL_GOOD ? OVL_ST_BIG_GOOD
                               : level == OVL_LEVEL_WARN ? OVL_ST_BIG_WARN
                                                             : OVL_ST_BIG_HOT);
    return (unsigned char)(level == OVL_LEVEL_GOOD ? OVL_ST_GOOD
                           : level == OVL_LEVEL_WARN ? OVL_ST_WARN
                                                         : OVL_ST_HOT);
}

/*
 * Receiver-side clean-up of one text row (NUL termination is forced by the
 * caller). Labels are single-line ASCII, so everything outside 0x20..0x7e is
 * blanked, except in table layouts where the cell separator and style bytes
 * must survive.
 */
static inline void ovl_sanitize_row(char *row, size_t len, int table_layout)
{
    if (!row || len == 0)
        return;
    row[len - 1] = '\0';
    for (char *c = row; *c; ++c) {
        const unsigned char u = (unsigned char)*c;
        if (u >= 0x20 && u <= 0x7e)
            continue;
        if (table_layout && (u == (unsigned char)OVL_CELL_SEP || ovl_is_style_byte(u)))
            continue;
        *c = ' ';
    }
}

#endif /* OVL_OVERLAY_STYLE_H */
