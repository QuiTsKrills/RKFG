// RKFG • AMD FidelityFX SDK 1.1.4, FSR 3.1.4. Saját Vulkan bemutatási sor.
#include "adapter.h"
#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <memory>
#include <vector>
struct RkAmd{
    FfxFsr3Context ctx{};
    std::vector<uint8_t> scratch;
    unsigned w,h;
    bool fg;
    uint64_t frame=0;
};
RkAmd* rkCreate(VkDevice d,VkPhysicalDevice gpu,unsigned w,unsigned h,bool fg){
    auto a=std::make_unique<RkAmd>();
    a->w=w;a->h=h;a->fg=fg;
    VkDeviceContext dev{d,gpu,vkGetDeviceProcAddr};
    FfxFsr3ContextDescription desc{};
    desc.maxRenderSize={w,h};desc.maxUpscaleSize=desc.displaySize={1920,1080};
    desc.flags=fg?0:FFX_FSR3_ENABLE_UPSCALING_ONLY;
    desc.backBufferFormat=FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    const auto count=FFX_FSR3_CONTEXT_COUNT;
    a->scratch.resize(ffxGetScratchMemorySizeVK(gpu,count));
    auto& iface=desc.backendInterfaceSharedResources;
    if(ffxGetInterfaceVK(&iface,ffxGetDeviceVK(&dev),a->scratch.data(),a->scratch.size(),count)!=FFX_OK)return nullptr;
    desc.backendInterfaceUpscaling=desc.backendInterfaceFrameInterpolation=iface;
    if(ffxFsr3ContextCreate(&a->ctx,&desc)!=FFX_OK)return nullptr;
    if(fg){
        FfxFrameGenerationConfig conf{};conf.frameGenerationEnabled=true;
        if(ffxFsr3ConfigureFrameGeneration(&a->ctx,&conf)!=FFX_OK){
            ffxFsr3ContextDestroy(&a->ctx);return nullptr;
        }
    }
    return a.release();
}
void rkDestroy(RkAmd* a){if(a){ffxFsr3ContextDestroy(&a->ctx);delete a;}}
void rkJitter(RkAmd* a,float&x,float&y){
    x=y=0;
    if(a&&a->w<1920)ffxFsr3GetJitterOffset(&x,&y,int(a->frame%65536),ffxFsr3GetJitterPhaseCount(a->w,1920));
}
static FfxResource image(VkImage im,VkFormat fmt,unsigned w,unsigned h,bool out=false){
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.extent={w,h,1};ci.format=fmt;ci.mipLevels=ci.arrayLayers=1;
    ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|(out?VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0);
    if(fmt==VK_FORMAT_D32_SFLOAT)ci.usage|=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    return ffxGetResourceVK((void*)im,ffxGetImageResourceDescriptionVK(im,ci),L"RKFG",out?FFX_RESOURCE_STATE_UNORDERED_ACCESS:FFX_RESOURCE_STATE_COMPUTE_READ);
}
bool rkFrame(RkAmd* a,VkCommandBuffer cmd,VkImage color,VkImage depth,VkImage motion,VkImage up,VkImage mid,float millis,bool reset){
    reset=reset||a->frame==0;
    FfxFsr3DispatchUpscaleDescription u{};
    u.commandList=ffxGetCommandListVK(cmd);u.frameID=a->frame;
    u.renderSize={a->w,a->h};u.upscaleSize={1920,1080};
    u.preExposure=1;u.cameraNear=.05f;u.cameraFar=64;u.cameraFovAngleVertical=.872664626f;
    u.frameTimeDelta=millis;u.viewSpaceToMetersFactor=1;u.reset=reset;
    u.color=image(color,VK_FORMAT_R8G8B8A8_UNORM,a->w,a->h);
    u.depth=image(depth,VK_FORMAT_D32_SFLOAT,a->w,a->h);
    u.motionVectors=image(motion,VK_FORMAT_R16G16_SFLOAT,a->w,a->h);
    u.motionVectorScale={-float(a->w),-float(a->h)};
    rkJitter(a,u.jitterOffset.x,u.jitterOffset.y);
    if(a->w<1920){
        u.upscaleOutput=image(up,VK_FORMAT_R8G8B8A8_UNORM,1920,1080,true);
        if(ffxFsr3ContextDispatchUpscale(&a->ctx,&u)!=FFX_OK)return false;
    }
    if(a->fg){
        FfxFsr3DispatchFrameGenerationPrepareDescription p{};
        p.commandList=u.commandList;p.frameID=u.frameID;p.depth=u.depth;p.motionVectors=u.motionVectors;
        p.jitterOffset=u.jitterOffset;p.motionVectorScale=u.motionVectorScale;p.renderSize=u.renderSize;
        p.frameTimeDelta=millis;p.cameraNear=u.cameraNear;p.cameraFar=u.cameraFar;
        p.cameraFovAngleVertical=u.cameraFovAngleVertical;p.viewSpaceToMetersFactor=1;
        if(ffxFsr3ContextDispatchFrameGenerationPrepare(&a->ctx,&p)!=FFX_OK)return false;
        FfxFrameGenerationDispatchDescription g{};
        g.commandList=u.commandList;g.frameID=u.frameID;g.numInterpolatedFrames=1;g.reset=reset;
        g.presentColor=a->w<1920?u.upscaleOutput:u.color;
        g.outputs[0]=image(mid,VK_FORMAT_R8G8B8A8_UNORM,1920,1080,true);
        g.minMaxLuminance[1]=100;g.backBufferTransferFunction=FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        g.interpolationRect={0,0,1920,1080};
        if(ffxFsr3DispatchFrameGeneration(&g)!=FFX_OK)return false;
    }
    ++a->frame;return true;
}
