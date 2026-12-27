#pragma once
#include <vulkan/vulkan.h>
// Az AMD állapotot és a parancsokat csak a renderelő szál használja.
struct RkAmd;
RkAmd* rkCreate(VkDevice device,VkPhysicalDevice gpu,unsigned w,unsigned h,bool fg);
void rkDestroy(RkAmd*);
void rkJitter(RkAmd*,float& x,float& y);
bool rkFrame(RkAmd*,VkCommandBuffer,VkImage color,VkImage depth,VkImage motion,
             VkImage up,VkImage mid,float millis,bool reset);
