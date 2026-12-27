#pragma once
#include "link.hpp"
#include "adapter.h"
#include "framegen.h"
namespace rkfg {
// A hívó kezeli a Vulkan eszközt, a képek élettartamát és a szinkronizálást.
class Renderer{
    RkAmd* amd=nullptr;
    fg_context* net=nullptr;
    Settings active{};
    unsigned slots=0;
public:
    Renderer()=default;
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    ~Renderer();
    uint64_t bytes=0;
    bool configure(VkDevice device,VkPhysicalDevice gpu,unsigned count,const Settings& settings,const void* weights,size_t size);
    void jitter(float& x,float& y){rkJitter(amd,x,y);}
    bool source(VkCommandBuffer cmd,VkImage rgb,VkImage depth,VkImage motion,VkImage up,VkImage mid,float dtMs,bool reset);
    bool interpolate(VkCommandBuffer cmd,unsigned slot,VkImageView prev,VkImageView next,VkImageView output,float t,bool reuseInputs=false);
};
}
