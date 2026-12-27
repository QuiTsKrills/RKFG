// RKFG 0.2.1 • GPL-3.0-or-later
#pragma once
#include "renderer.hpp"
namespace rkfg {
// Csak a hívó saját, feloldott színképe. A bejövő képet visszatesszük az eredeti állapotba.
struct InputImage {
    VkImage image;
    VkFormat format;
    VkExtent2D extent;
    VkImageLayout layout;
    uint64_t serial; // növekvő forrássorszám, újraindításkor reset()
};
class Capture {
    struct Frame{VkImage image{};VkImageView view{};VkDeviceMemory mem{};};
    Frame ring[2]{};
    VkDevice dev{};
    VkPhysicalDevice gpu{};
    unsigned index=0,used=0;
    uint64_t last=0;
    VkExtent2D previous{};
    VkFormat format=VK_FORMAT_UNDEFINED;
    void release();
public:
    Capture()=default;
    Capture(const Capture&)=delete;
    Capture& operator=(const Capture&)=delete;
    ~Capture(){release();}
    bool init(VkDevice,VkPhysicalDevice);
    void reset(){used=0;last=0;}
    bool ready()const{return used==2;}
    VkImageView latest()const{return used?ring[index].view:VK_NULL_HANDLE;}
    VkImageView older()const{return ready()?ring[index^1].view:VK_NULL_HANDLE;}
    bool record(VkCommandBuffer,const InputImage&,VkBuffer sample=VK_NULL_HANDLE);
    bool generate(Renderer& r,VkCommandBuffer cmd,unsigned slot,VkImageView dst,float t)const{
        return ready()&&r.interpolate(cmd,slot,older(),latest(),dst,t);
    }
};
}
