// RKFG 0.2.1 • GPL-3.0-or-later
#include "capture.hpp"
#include <array>
namespace rkfg {
void Capture::release(){
    if(!dev)return;
    for(auto& f:ring){
        if(f.view)vkDestroyImageView(dev,f.view,nullptr);
        if(f.image)vkDestroyImage(dev,f.image,nullptr);
        if(f.mem)vkFreeMemory(dev,f.mem,nullptr);
        f={};
    }
    reset();dev=nullptr;gpu=nullptr;
}
bool Capture::init(VkDevice d,VkPhysicalDevice g){
    if(!d||!g||dev)return false;
    dev=d;gpu=g;
    VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(g,&props);
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_R8G8B8A8_UNORM;ci.extent={1920,1080,1};
    ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    for(auto& f:ring){
        if(vkCreateImage(d,&ci,nullptr,&f.image)!=VK_SUCCESS){release();return false;}
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(d,f.image,&req);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;
        unsigned n=props.memoryTypeCount;
        for(unsigned i=0;i<props.memoryTypeCount;i++){
            if(!(req.memoryTypeBits&(1u<<i)))continue;
            n=i;if(props.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)break;
        }
        a.memoryTypeIndex=n;
        if(n==props.memoryTypeCount||vkAllocateMemory(d,&a,nullptr,&f.mem)!=VK_SUCCESS||
           vkBindImageMemory(d,f.image,f.mem,0)!=VK_SUCCESS){release();return false;}
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image=f.image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=ci.format;
        v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        if(vkCreateImageView(d,&v,nullptr,&f.view)!=VK_SUCCESS){release();return false;}
    }
    return true;
}
static void barrier(VkCommandBuffer cmd,VkImage im,VkImageLayout a,VkImageLayout b,VkAccessFlags from,VkAccessFlags to){
    VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    m.srcAccessMask=from;m.dstAccessMask=to;m.image=im;m.oldLayout=a;m.newLayout=b;
    m.srcQueueFamilyIndex=m.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    m.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0,0,nullptr,0,nullptr,1,&m);
}
bool Capture::record(VkCommandBuffer cmd,const InputImage& in,VkBuffer sample){
    auto w=in.extent.width,h=in.extent.height;
    if(!dev||!cmd||!in.image||!w||!h||w>8192||h>8192||(used&&in.serial<=last))return false;
    if(in.layout!=VK_IMAGE_LAYOUT_GENERAL&&in.layout!=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL&&
       in.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&in.layout!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL&&
       in.layout!=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)return false;
    if(in.format!=VK_FORMAT_R8G8B8A8_UNORM&&in.format!=VK_FORMAT_B8G8R8A8_UNORM)return false;
    const bool copy=w==1920&&h==1080&&in.format==VK_FORMAT_R8G8B8A8_UNORM;
    if(!copy){
        VkFormatProperties src{},dst{};
        vkGetPhysicalDeviceFormatProperties(gpu,in.format,&src);
        vkGetPhysicalDeviceFormatProperties(gpu,VK_FORMAT_R8G8B8A8_UNORM,&dst);
        if(!(src.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT)||
           !(dst.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT))return false;
    }
    if(previous.width!=w||previous.height!=h||format!=in.format)reset();
    previous=in.extent;format=in.format;last=in.serial;index^=1;
    auto dst=ring[index].image;
    constexpr auto read=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,write=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto any=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
    barrier(cmd,in.image,in.layout,read,any,VK_ACCESS_TRANSFER_READ_BIT);
    barrier(cmd,dst,VK_IMAGE_LAYOUT_UNDEFINED,write,0,VK_ACCESS_TRANSFER_WRITE_BIT);
    const VkImageSubresourceLayers layer{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    if(copy){
        VkImageCopy r{layer,{},layer,{},{1920,1080,1}};
        vkCmdCopyImage(cmd,in.image,read,dst,write,1,&r);
    }else{
        VkImageBlit r{layer,{{},{int(w),int(h),1}},layer,{{},{1920,1080,1}}};
        vkCmdBlitImage(cmd,in.image,read,dst,write,1,&r,VK_FILTER_NEAREST);
    }
    barrier(cmd,in.image,read,in.layout,VK_ACCESS_TRANSFER_READ_BIT,any);
    // Opcionális diagnosztika: 32×18 pont. Csak külön kéréskor és szabad pufferrel.
    if(sample){
        barrier(cmd,dst,write,read,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
        static const auto regions=[]{
            std::array<VkBufferImageCopy,576> a{};
            for(int i=0;i<576;i++){
                auto& r=a[i];r.bufferOffset=4*i;r.imageExtent={1,1,1};
                r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
                r.imageOffset={30+i%32*60,30+i/32*60,0};
            }
            return a;
        }();
        vkCmdCopyImageToBuffer(cmd,dst,read,sample,regions.size(),regions.data());
        VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
    }
    barrier(cmd,dst,sample?read:write,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT|(sample?VK_ACCESS_TRANSFER_READ_BIT:0),VK_ACCESS_SHADER_READ_BIT);
    if(used<2)++used;
    return true;
}
}
