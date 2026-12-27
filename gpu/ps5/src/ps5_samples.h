/*
 * PS5 Vulkan Template - what the title's parts share.
 *
 * Copyright (C) 2026 Mihawk
 *
 * This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
 */
#pragma once

#include "platform.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class VulkanExampleBase;

/* One sample linked into the title (samples.cpp). */
struct Ps5Sample {
	const char *id;          // its folder under examples/ and shaders/glsl/
	const char *title;       // the name the menu shows
	const char *description; // one line under it
	bool inMenu;             // proven on the console (ps5/README.md); test runs reach every sample
	VulkanExampleBase *(*create)();
};

extern const Ps5Sample ps5Samples[];
extern const size_t ps5SampleCount;

struct pad &ps5_pad();
