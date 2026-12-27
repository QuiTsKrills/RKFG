// GPL-3.0-or-later
#include "renderer.hpp"
namespace rkfg {
Renderer::~Renderer(){if(net)fg_context_destroy(net);rkDestroy(amd);}
// Csak motor-, skála- vagy hálóméretváltáskor, lezárt GPU-munka után.
bool Renderer::configure(VkDevice d,VkPhysicalDevice gpu,unsigned count,const Settings& s,const void* weights,size_t size){
    if(!d||!gpu||!count||count>8||s.scale<0||s.scale>3||s.engine<0||s.engine>2||
       (s.engine==2&&s.target!=s.base*2))return false;
    if(net){fg_context_destroy(net);net=nullptr;}
    rkDestroy(amd);amd=nullptr;bytes=0;active={};slots=0;
    if(s.engine==1){
        if(!weights||!size)return false;
        fg_create_info info{d,gpu,1920,1080,count,VK_FORMAT_R8G8B8A8_UNORM};
        char err[256]{};
        if(fg_context_create(&info,&net,err,sizeof err)!=VK_SUCCESS)return false;
        if(fg_context_load_network(net,s.quality,&bytes,weights,size,err,sizeof err)!=VK_SUCCESS){
            fg_context_destroy(net);net=nullptr;return false;
        }
    }
    if(s.scale||s.engine==2){
        amd=rkCreate(d,gpu,s.width(),s.height(),s.engine==2);
        if(!amd){if(net)fg_context_destroy(net);net=nullptr;bytes=0;return false;}
    }
    active=s;slots=count;return true;
}
bool Renderer::source(VkCommandBuffer cmd,VkImage rgb,VkImage depth,VkImage motion,VkImage up,VkImage mid,float dt,bool reset){
    if(!slots||!cmd||!rgb)return false;
    if(!amd)return true;
    if(!depth||!motion||(active.scale&&!up)||(active.engine==2&&!mid)||!(dt>0))return false;
    return rkFrame(amd,cmd,rgb,depth,motion,up,mid,dt,reset);
}
bool Renderer::interpolate(VkCommandBuffer cmd,unsigned slot,VkImageView a,VkImageView b,VkImageView dst,float t,bool reuseInputs){
    if(!net||!cmd||slot>=slots||!a||!b||!dst||!(t>0&&t<1))return false;
    fg_frame_pair pair{};pair.prev_color=a;pair.next_color=b;pair.t=t;pair.reuse_inputs=reuseInputs;
    fg_record_generate(net,cmd,slot,FG_METHOD_NEURAL,&pair,dst);
    return true;
}
}
