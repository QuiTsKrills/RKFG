#include "readback.hpp"
#include <cstring>
#include <fstream>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <vector>
#define OK(x) do{if((x)!=VK_SUCCESS){fprintf(stderr,"VK error line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char**argv){
 bool fg=true;unsigned w=1920,h=1080;
 VkInstance instance;VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.apiVersion=VK_API_VERSION_1_3;
 VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&ai;
 OK(vkCreateInstance(&ci,nullptr,&instance));uint32_t count=1;VkPhysicalDevice gpu;
 OK(vkEnumeratePhysicalDevices(instance,&count,&gpu));float prio=1;
 VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qci.queueCount=1;qci.pQueuePriorities=&prio;
 VkPhysicalDeviceFeatures feats{};vkGetPhysicalDeviceFeatures(gpu,&feats);
 VkPhysicalDeviceFeatures selected{};
 selected.shaderStorageImageExtendedFormats=feats.shaderStorageImageExtendedFormats;
 selected.shaderStorageImageWriteWithoutFormat=feats.shaderStorageImageWriteWithoutFormat;
 selected.shaderStorageImageReadWithoutFormat=feats.shaderStorageImageReadWithoutFormat;
 feats=selected;
 VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dci.pQueueCreateInfos=&qci;dci.queueCreateInfoCount=1;dci.pEnabledFeatures=&feats;
 VkPhysicalDeviceMaintenance4Features m4{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_4_FEATURES};m4.maintenance4=VK_TRUE;dci.pNext=&m4;
 VkDevice dev;OK(vkCreateDevice(gpu,&dci,nullptr,&dev));VkQueue q;vkGetDeviceQueue(dev,0,0,&q);
 VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};VkCommandPool pool;
 OK(vkCreateCommandPool(dev,&pi,nullptr,&pool));VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};alloc.commandPool=pool;alloc.commandBufferCount=1;
 VkCommandBuffer cmd;OK(vkAllocateCommandBuffers(dev,&alloc,&cmd));
 VkImage imgs[5];VkDeviceMemory mem[5];VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cmd,&begin));
 VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};const unsigned bytes=w*h*4;bi.size=bytes*3+2304;bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
 VkBuffer buf;OK(vkCreateBuffer(dev,&bi,nullptr,&buf));VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,buf,&req);
 VkPhysicalDeviceMemoryProperties prop;vkGetPhysicalDeviceMemoryProperties(gpu,&prop);
 VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=req.size;
 unsigned flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
 while(mi.memoryTypeIndex<prop.memoryTypeCount&&(!(req.memoryTypeBits&(1u<<mi.memoryTypeIndex))||
       (prop.memoryTypes[mi.memoryTypeIndex].propertyFlags&flags)!=flags))++mi.memoryTypeIndex;
 if(mi.memoryTypeIndex>=prop.memoryTypeCount)return 5;
 VkDeviceMemory readback;OK(vkAllocateMemory(dev,&mi,nullptr,&readback));OK(vkBindBufferMemory(dev,buf,readback,0));

 void* addr;OK(vkMapMemory(dev,readback,0,bi.size,0,&addr));auto* data=(unsigned char*)addr;
 if(fread(data+4096,bytes,2,stdin)!=2)return 8;
 rkfg::Readback rb;assert(rb.init(dev,gpu));std::string rgb;
 for(int i=0;i<5;i++){
 VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};c.imageType=VK_IMAGE_TYPE_2D;c.format=i==1?VK_FORMAT_D32_SFLOAT:i==2?VK_FORMAT_R16G16_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM;
 c.extent={i>=3?1920:w,i>=3?1080:h,1};c.mipLevels=c.arrayLayers=1;c.samples=VK_SAMPLE_COUNT_1_BIT;
 c.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|(i>=3?VK_IMAGE_USAGE_STORAGE_BIT:0)|(i==1?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:0);
 OK(vkCreateImage(dev,&c,nullptr,&imgs[i]));VkMemoryRequirements req;vkGetImageMemoryRequirements(dev,imgs[i],&req);
 VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};m.allocationSize=req.size;m.memoryTypeIndex=__builtin_ctz(req.memoryTypeBits);
 OK(vkAllocateMemory(dev,&m,nullptr,&mem[i]));OK(vkBindImageMemory(dev,imgs[i],mem[i],0));
 VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};bar.image=imgs[i];bar.subresourceRange={VkImageAspectFlags(i==1?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,1,0,1};
 bar.newLayout=VK_IMAGE_LAYOUT_GENERAL;bar.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&bar);
 VkClearColorValue color{{.25f,.5f,.75f,1}};if(i>=2)color={};VkClearDepthStencilValue dep{.5f,0};
 if(i==1)vkCmdClearDepthStencilImage(cmd,imgs[i],bar.newLayout,&dep,1,&bar.subresourceRange);
 else vkCmdClearColorImage(cmd,imgs[i],bar.newLayout,&color,1,&bar.subresourceRange);
 bar.oldLayout=bar.newLayout;bar.newLayout=i>=3?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;bar.srcAccessMask=bar.dstAccessMask;bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&bar);
 }
 for(int k=0;k<2;k++){
   if(k){OK(vkResetCommandPool(dev,pool,0));OK(vkBeginCommandBuffer(cmd,&begin));}
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=imgs[0];b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkBufferImageCopy copy{};copy.bufferOffset=4096+bytes*k;copy.imageExtent={w,h,1};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   vkCmdCopyBufferToImage(cmd,buf,imgs[0],b.newLayout,1,&copy);
   std::swap(b.oldLayout,b.newLayout);b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
   assert(rb.record(cmd,imgs[0],k,1.+k));
   assert(!rb.record(cmd,imgs[0],k,1.+k));
   assert(!rb.collect(k^1,rgb));
   OK(vkEndCommandBuffer(cmd));VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
   OK(vkQueueSubmit(q,1,&sub,nullptr));OK(vkQueueWaitIdle(q));
   assert(rb.collect(k,rgb)&&rgb.size()==62208);
   for(int i=0;i<192*108;i++){
     auto offset=copy.bufferOffset+4*((5+10*(i/192))*w+(5+10*(i%192)));
     assert(!memcmp(rgb.data()+i*3,data+offset,3));
   }
   fprintf(stderr,"GPU readback frame %d: 20736 RGB pixels OK\n",k);
   std::ofstream out("/tmp/frame"+std::to_string(k)+".rgb",std::ios::binary);
   out.write(rgb.data(),rgb.size());
 }
 rb.release();
 vkUnmapMemory(dev,readback);vkDestroyBuffer(dev,buf,nullptr);vkFreeMemory(dev,readback,nullptr);
 for(int i=0;i<5;i++){vkDestroyImage(dev,imgs[i],nullptr);vkFreeMemory(dev,mem[i],nullptr);}
 vkDestroyCommandPool(dev,pool,nullptr);vkDestroyDevice(dev,nullptr);vkDestroyInstance(instance,nullptr);
}
