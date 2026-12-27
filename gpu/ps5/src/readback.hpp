// RKFG 0.2.1 • GPL-3.0-or-later
#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>
namespace rkfg {
// A mintavétel egyetlen szabad pufferbe történik, legfeljebb másodpercenként kétszer.
// A befejezést a hívó az eredeti képkocka fence-ével ellenőrzi.
class Readback {
    VkDevice dev{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* mapped=nullptr;
    int pending=-1;
    double next=0;
public:
    Readback()=default;
    Readback(const Readback&)=delete;
    Readback& operator=(const Readback&)=delete;
    ~Readback(){release();}
    void release(){
        if(!dev)return;
        if(mapped)vkUnmapMemory(dev,memory);
        if(buffer)vkDestroyBuffer(dev,buffer,nullptr);
        if(memory)vkFreeMemory(dev,memory,nullptr);
        dev=nullptr;buffer=nullptr;memory=nullptr;mapped=nullptr;pending=-1;
    }
    bool init(VkDevice d,VkPhysicalDevice gpu){
        if(!d||!gpu||dev)return false;
        dev=d;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=1920*1080*4;info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if(vkCreateBuffer(dev,&info,nullptr,&buffer)!=VK_SUCCESS){release();return false;}
        VkMemoryRequirements req{};vkGetBufferMemoryRequirements(dev,buffer,&req);
        VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(gpu,&props);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;
        const unsigned mask=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        unsigned n=props.memoryTypeCount;
        for(unsigned i=0;i<props.memoryTypeCount;++i){
            auto flags=props.memoryTypes[i].propertyFlags;
            if((req.memoryTypeBits&(1u<<i))&&(flags&mask)==mask){
                n=i;if(flags&VK_MEMORY_PROPERTY_HOST_CACHED_BIT)break;
            }
        }
        alloc.memoryTypeIndex=n;
        if(n==props.memoryTypeCount||vkAllocateMemory(dev,&alloc,nullptr,&memory)!=VK_SUCCESS||
           vkBindBufferMemory(dev,buffer,memory,0)!=VK_SUCCESS||
           vkMapMemory(dev,memory,0,info.size,0,&mapped)!=VK_SUCCESS){release();return false;}
        return true;
    }
    // A bemenet a saját, 1920×1080-as RGBA8 eredeti, FG és menü előtt.
    bool record(VkCommandBuffer cmd,VkImage image,int slot,double now){
        if(!mapped||!cmd||!image||slot<0||pending>=0||now<next)return false;
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};b.image=image;
        b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={1920,1080,1};
        vkCmdCopyImageToBuffer(cmd,image,b.newLayout,buffer,1,&copy);
        b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
            0,1,&host,0,nullptr,1,&b);
        pending=slot;next=now+.5;return true;
    }
    bool collect(int completedSlot,std::string& rgb){
        if(!mapped||pending<0||pending!=completedSlot)return false;
        rgb.resize(192*108*3);
        auto p=static_cast<const unsigned char*>(mapped);
        for(int y=0;y<108;y++)for(int x=0;x<192;x++){
            unsigned src=((10*y+5)*1920+10*x+5)*4;
            for(unsigned k=0;k<3;k++)rgb[(y*192+x)*3+k]=char(p[src+k]);
        }
        pending=-1;return true;
    }
};
}
