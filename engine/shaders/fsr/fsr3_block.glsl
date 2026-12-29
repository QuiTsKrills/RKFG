// SPDX-License-Identifier: MIT. FSR 3.1 frame interpolation; credits: THIRD_PARTY_NOTICES.txt.
// Copyright (C) Advanced Micro Devices, Inc., for what comes from the FidelityFX SDK.
#ifndef FSR3_BLOCK_GLSL
#define FSR3_BLOCK_GLSL
layout(set = 0, binding = 0, std140) uniform Fsr3Block
{
    uint flags;
    uint level;
    uint num_levels;
    uint dir;
    float t;
    uint w;
    uint h;
    uint seq;
    uint rw;
    uint rh;
    uint pass;
    uint mask_b;
    uint mask_a;
    uint ui;
} pc;
const uint FRAME_TAG = 240u; // the number of the game's frame, written by the command list
uint luma_at(sampler2D s, ivec2 q) { return uint(texelFetch(s, q, 0).x * 255.0 + 0.5); }
vec4 luma_px(uint l) { return vec4(float(l) / 255.0, 0.0, 0.0, 0.0); }
#endif
