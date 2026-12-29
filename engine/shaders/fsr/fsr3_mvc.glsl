// SPDX-License-Identifier: MIT. FSR 3.1 frame interpolation; credits: THIRD_PARTY_NOTICES.txt.
// Copyright (C) Advanced Micro Devices, Inc., for what comes from the FidelityFX SDK.
#ifndef FSR3_MVC_GLSL
#define FSR3_MVC_GLSL
const uint MVC_TAG = 228u;
uint mvc_tag(uint frame) { return MVC_TAG + (frame & 3u); }
#endif
