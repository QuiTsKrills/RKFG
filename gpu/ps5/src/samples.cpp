// Copyright (C) 2026 Mihawk • MIT
#include "ps5_samples.h"

#define PS5_SAMPLES \
	SAMPLE(framegenlab, true, "RKFG", "RKFG")

#define SAMPLE(id, menu, title, description) \
	namespace sample_##id { VulkanExampleBase *createExample(); }
PS5_SAMPLES
#undef SAMPLE

#define SAMPLE(id, menu, title, description) { #id, title, description, menu, sample_##id::createExample },
const Ps5Sample ps5Samples[] = { PS5_SAMPLES };
#undef SAMPLE

const size_t ps5SampleCount = sizeof(ps5Samples) / sizeof(ps5Samples[0]);

