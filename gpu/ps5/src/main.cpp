// RKFG • Egyetlen jelenet, közvetlen indítás. MIT, Copyright (C) 2026 Mihawk
#include "vulkanexamplebase.h"
#include "ps5_samples.h"
#include <iostream>
#if !defined(PS5_HOST_REFERENCE)
extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char *name);
#endif

int main()
{
	platform_init(PS5_TITLE_NAME);
	// The samples report on std::cout and std::cerr: both reach klog
	std::cout.rdbuf(std::cerr.rdbuf());
	pad_open();
#if defined(PS5_HOST_REFERENCE)
	// The PC's Vulkan loader
	if (volkInitialize() != VK_SUCCESS) {
		say("no Vulkan loader");
		return 1;
	}
#else
	// Vulkan's commands come from the RADV linked into the title, through volk
	volkInitializeCustom(vk_icdGetInstanceProcAddr);
#endif


    VulkanExampleBase *demo=nullptr;
    int status=1;
    try {
        demo=ps5Samples[0].create();
        demo->ps5.optionsEnds=false;
        if(demo->initVulkan()){
            demo->prepare();
            demo->renderLoop();
            status=0;
        }
    } catch(const std::exception& e){say("RKFG: %s",e.what());}
    if(demo && demo->vulkanDevice)vkDeviceWaitIdle(demo->vulkanDevice->logicalDevice);
    delete demo;
    return status;
}
