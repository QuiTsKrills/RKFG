// SPDX-License-Identifier: GPL-3.0-or-later
// LSFG 4 in RKFG Test: runs the Vulkan part of the user's own lsfg4.bin (tools/lsfg/make.py). RKFG has nothing of it.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>
namespace rkfg {
class Lsfg{
    struct Head{uint32_t magic,version,bytes,sum,images,programs,high,code,passes[4],binds,empty,memory,w,h,app;};
    struct Img{uint32_t offset,w,h,format;};
    struct Prog{uint32_t at,size,zero,x,y,z;char kind[24];};
    struct Pass{uint16_t program,gx,gy,wait,bind[2];uint32_t first()const{return bind[0]|uint32_t(bind[1])<<16;}};
    struct Bind{uint16_t image,mode;};
    enum{ADDED=0xfffd,NEWER,OLDER,SLOTS=2,FRAMES=4}; // the scene's two pictures; frames on their way to the GPU at most
    std::vector<uint8_t> file;const Head* h=nullptr;const uint8_t* block=nullptr;const Img* img=nullptr;const Prog* prog=nullptr;const Pass* pass=nullptr;const Bind* bind=nullptr;const uint8_t* code=nullptr;
    VkDevice dev=VK_NULL_HANDLE;VkPhysicalDevice gpu=VK_NULL_HANDLE;
    struct Pipe{VkDescriptorSetLayout s;VkPipelineLayout l;VkPipeline p;};std::vector<Pipe> pipes;
    typedef std::tuple<uint32_t,uint32_t,uint32_t,uint32_t> Key;
    struct Own{VkImage i=VK_NULL_HANDLE;VkImageView v=VK_NULL_HANDLE;VkDeviceSize at=0;};std::map<Key,Own> own;Own spare;
    std::vector<VkDeviceMemory> memory;VkSampler smp[4]{};VkBuffer ubo=VK_NULL_HANDLE;uint8_t* mapped=nullptr;VkDescriptorPool pool=VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> real[SLOTS],mid[SLOTS*FRAMES];
    bool fresh=true;int seen=0,last=-1;
    static constexpr VkDeviceSize STEP=256;
    static VkFormat format(uint32_t f){return f==1?VK_FORMAT_R8_UNORM:f==13?VK_FORMAT_R16_SFLOAT:f==29?VK_FORMAT_R16G16_SFLOAT:f==71?VK_FORMAT_R16G16B16A16_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM;}
    const Pass* list(int n,uint32_t& count)const{const Pass* p=pass;for(int i=0;i<n;i++)p+=h->passes[i];count=h->passes[n];return p;}
    bool parse(const char* path,uint32_t w,uint32_t hh){
        FILE* f=fopen(path,"rb");if(!f)return false;
        fseek(f,0,SEEK_END);const long n=ftell(f);rewind(f);
        bool ok=n>long(sizeof(Head))&&n<=0x400000;if(ok){file.resize(size_t(n));ok=fread(file.data(),1,file.size(),f)==file.size();}fclose(f);if(!ok)return false;
        for(size_t at=0;at+sizeof(Head)<=file.size();){
            const Head* p=reinterpret_cast<const Head*>(file.data()+at);
            if(p->magic!=0x344c4b52||p->version!=2||p->bytes<sizeof(Head)||p->bytes%4||p->bytes>file.size()-at)return false;
            if(p->app&&p->w==w&&p->h==hh){h=p;break;}
            at+=p->bytes;
        }
        if(!h)return false;
        const uint32_t* words=reinterpret_cast<const uint32_t*>(h);uint32_t sum=2166136261u;
        for(uint32_t i=0;i<h->bytes/4;i++)if(i!=3)sum=(sum^words[i])*16777619u;
        if(sum!=h->sum)return false; // whole and as the converter wrote it: its numbers can be relied on
        block=reinterpret_cast<const uint8_t*>(h+1);img=reinterpret_cast<const Img*>(block+32);prog=reinterpret_cast<const Prog*>(img+h->images);
        pass=reinterpret_cast<const Pass*>(reinterpret_cast<const uint32_t*>(prog+h->programs)+h->high);uint32_t all=0;for(uint32_t p:h->passes)all+=p;
        bind=reinterpret_cast<const Bind*>(pass+all);code=reinterpret_cast<const uint8_t*>(bind+h->binds);
        return code+h->code==reinterpret_cast<const uint8_t*>(h)+h->bytes;
    }
    uint32_t type(uint32_t bits,VkMemoryPropertyFlags want)const{
        VkPhysicalDeviceMemoryProperties p;vkGetPhysicalDeviceMemoryProperties(gpu,&p);
        for(uint32_t i=0;i<p.memoryTypeCount;i++)if(bits>>i&1&&(p.memoryTypes[i].propertyFlags&want)==want)return i;
        return ~0u;
    }
    bool allocate(VkDeviceSize n,uint32_t kind,VkDeviceMemory& m){
        const VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,n,kind};
        if(kind==~0u||vkAllocateMemory(dev,&a,nullptr,&m))return false;
        memory.push_back(m);return true;
    }
    bool create(uint32_t w,uint32_t hh,VkFormat f,Own& o,VkMemoryRequirements& q){
        VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};c.imageType=VK_IMAGE_TYPE_2D;c.format=f;c.extent={w,hh,1};c.mipLevels=c.arrayLayers=1;c.samples=VK_SAMPLE_COUNT_1_BIT;
        c.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if(vkCreateImage(dev,&c,nullptr,&o.i))return false;
        vkGetImageMemoryRequirements(dev,o.i,&q);return true;
    }
    bool images(){
        std::vector<std::pair<Own*,VkFormat>> all;VkDeviceSize total=0;uint32_t bits=~0u;
        const auto one=[&](Own& o,uint32_t w,uint32_t hh,VkFormat f){
            VkMemoryRequirements q;if(!create(w,hh,f,o,q))return false;
            o.at=(total+q.alignment-1)/q.alignment*q.alignment;total=o.at+q.size;bits&=q.memoryTypeBits;all.push_back({&o,f});return true;
        };
        for(uint32_t i=0;i<h->images;i++){const Img& m=img[i];auto r=own.emplace(Key(m.offset,m.w,m.h,m.format),Own{});if(r.second&&!one(r.first->second,m.w,m.h,format(m.format)))return false;}
        if(!one(spare,h->w,h->h,VK_FORMAT_R8G8B8A8_UNORM))return false;
        VkDeviceMemory m;if(!allocate(total,type(bits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),m))return false;
        for(auto& a:all){
            VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=a.first->i;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=a.second;v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            if(vkBindImageMemory(dev,a.first->i,m,a.first->at)||vkCreateImageView(dev,&v,nullptr,&a.first->v))return false;
        }
        return true;
    }
    static VkDescriptorType kindOf(char k){return k=='S'?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:k=='I'?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;}
    bool programs(){
        for(uint32_t i=0;i<h->programs;i++){
            const Prog& g=prog[i];Pipe p{};pipes.push_back(p);Pipe& to=pipes.back();
            std::vector<VkDescriptorSetLayoutBinding> b;for(uint32_t j=0;g.kind[j];j++)if(g.kind[j]!='B')b.push_back({j,kindOf(g.kind[j]),1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr});
            const VkDescriptorSetLayoutCreateInfo s{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,nullptr,0,uint32_t(b.size()),b.data()};if(vkCreateDescriptorSetLayout(dev,&s,nullptr,&to.s))return false;
            VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};l.setLayoutCount=1;l.pSetLayouts=&to.s;if(vkCreatePipelineLayout(dev,&l,nullptr,&to.l))return false;
            const VkShaderModuleCreateInfo c{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,nullptr,0,g.size,reinterpret_cast<const uint32_t*>(code+g.at)};VkShaderModule m;if(vkCreateShaderModule(dev,&c,nullptr,&m))return false;
            VkComputePipelineCreateInfo q{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};q.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,VK_SHADER_STAGE_COMPUTE_BIT,m,"main",nullptr};q.layout=to.l;
            const VkResult r=vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&q,nullptr,&to.p);vkDestroyShaderModule(dev,m,nullptr);if(r)return false;
        }
        return true;
    }
    // One set for each pass. slot: which of the two pictures is the newer one, which is also the graph's state.
    bool sets(std::vector<VkDescriptorSet>& to,int which,int slot,VkDeviceSize settings,const VkImageView* pictures,VkImageView added){
        uint32_t n;const Pass* p=list(which,n);
        for(uint32_t i=0;i<n;i++){
            const Prog& g=prog[p[i].program];const VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,nullptr,pool,1,&pipes[p[i].program].s};VkDescriptorSet d;if(vkAllocateDescriptorSets(dev,&a,&d))return false;
            for(uint32_t j=0;g.kind[j];j++){
                if(g.kind[j]=='B')continue;
                const Bind& b=bind[p[i].first()+j];VkDescriptorImageInfo ii{};const VkDescriptorBufferInfo bi{ubo,settings,32};
                VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,d,j,0,1,kindOf(g.kind[j]),&ii,&bi,nullptr};
                if(g.kind[j]!='U'){
                    const bool game=b.image>=NEWER;
                    ii={g.kind[j]=='S'?smp[b.mode&3]:VK_NULL_HANDLE,game?pictures[b.image==NEWER?slot:slot^1]:b.image==ADDED?added:own.at(Key(img[b.image].offset,img[b.image].w,img[b.image].h,img[b.image].format)).v,game?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_GENERAL};
                }
                vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
            }
            to.push_back(d);
        }
        return true;
    }
    static void barrier(VkCommandBuffer c,VkPipelineStageFlags from=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT){
        const VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,VkAccessFlags(from==VK_PIPELINE_STAGE_TRANSFER_BIT?VK_ACCESS_TRANSFER_WRITE_BIT:VK_ACCESS_SHADER_WRITE_BIT),VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
        vkCmdPipelineBarrier(c,from,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&m,0,nullptr,0,nullptr);
    }
    void record(VkCommandBuffer c,int which,const std::vector<VkDescriptorSet>& s){
        uint32_t n;const Pass* p=list(which,n);int now=-1;
        for(uint32_t i=0;i<n;i++){
            if(p[i].wait)barrier(c);
            const Pipe& q=pipes[p[i].program];if(now!=p[i].program){vkCmdBindPipeline(c,VK_PIPELINE_BIND_POINT_COMPUTE,q.p);now=p[i].program;}
            vkCmdBindDescriptorSets(c,VK_PIPELINE_BIND_POINT_COMPUTE,q.l,0,1,&s[i],0,nullptr);vkCmdDispatch(c,p[i].gx,p[i].gy,1);
        }
    }
public:
    bool ready()const{return h&&pool;}
    // pictures: the two the scene is drawn to, in turn; to: where the added frame goes. In the layouts the scene leaves them in.
    bool load(VkDevice d,VkPhysicalDevice g,const char* path,uint32_t w,uint32_t hh,const VkImageView* pictures,VkImageView to){
        destroy();dev=d;gpu=g;
        const auto all=[&]{
            if(!parse(path,w,hh)||!images()||!programs())return false;
            for(int i=0;i<4;i++){VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};s.magFilter=s.minFilter=i&1?VK_FILTER_LINEAR:VK_FILTER_NEAREST;s.addressModeU=s.addressModeV=s.addressModeW=i&2?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;if(vkCreateSampler(dev,&s,nullptr,&smp[i]))return false;}
            VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};b.size=STEP*(FRAMES+1);b.usage=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;if(vkCreateBuffer(dev,&b,nullptr,&ubo))return false;
            VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,ubo,&q);VkDeviceMemory m;if(!allocate(q.size,type(q.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT),m)||vkBindBufferMemory(dev,ubo,m,0)||vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,reinterpret_cast<void**>(&mapped)))return false;
            for(int i=0;i<=FRAMES;i++)memcpy(mapped+STEP*i,block,32);
            uint32_t n[3]={1,1,1},sets_=0;for(int l=0;l<4;l++){uint32_t c;const Pass* p=list(l,c);const uint32_t times=l<2?1:FRAMES;sets_+=c*times;for(uint32_t i=0;i<c;i++)for(const char* k=prog[p[i].program].kind;*k;k++)n[*k=='S'?0:*k=='I'?1:2]+=times;}
            const VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,n[0]},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,n[1]},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,n[2]}};
            const VkDescriptorPoolCreateInfo p{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,nullptr,0,sets_,3,sizes};if(vkCreateDescriptorPool(dev,&p,nullptr,&pool))return false;
            for(int s=0;s<SLOTS;s++){
                if(!sets(real[s],s,s,0,pictures,spare.v))return false;
                for(int i=0;i<FRAMES;i++)if(!sets(mid[s*FRAMES+i],2+s,s,STEP*(i+1),pictures,to))return false;
            }
            return true;
        };
        if(all())return true;
        destroy();return false;
    }
    // A new picture was drawn to `slot`. True: the added frames before it can be made
    bool drawn(VkCommandBuffer c,int slot){
        if(fresh){
            fresh=false;std::vector<VkImageMemoryBarrier> b;const VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            const auto each=[&](Own& o){VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};m.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;m.newLayout=VK_IMAGE_LAYOUT_GENERAL;m.srcQueueFamilyIndex=m.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;m.image=o.i;m.subresourceRange=r;b.push_back(m);};
            for(auto& o:own)each(o.second);each(spare);
            vkCmdPipelineBarrier(c,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,uint32_t(b.size()),b.data());
            const VkClearColorValue zero{};for(auto& m:b)vkCmdClearColorImage(c,m.image,VK_IMAGE_LAYOUT_GENERAL,&zero,1,&r);
            barrier(c,VK_PIPELINE_STAGE_TRANSFER_BIT);
        }else barrier(c);
        record(c,slot,real[slot]);seen=last==(slot^1)?seen+1:1;last=slot;return seen>1;
    }
    void lost(){seen=0;last=-1;} // a picture was drawn without it
    bool able()const{return ready()&&seen>1;}
    // The frame at t between the last two pictures; frame: which command buffer this is
    void added(VkCommandBuffer c,int frame,float t){memcpy(mapped+STEP*(frame%FRAMES+1)+20,&t,4);barrier(c);record(c,2+last,mid[last*FRAMES+frame%FRAMES]);}
    void destroy(){
        if(dev){
            for(auto& p:pipes){vkDestroyPipeline(dev,p.p,nullptr);vkDestroyPipelineLayout(dev,p.l,nullptr);vkDestroyDescriptorSetLayout(dev,p.s,nullptr);}
            const auto one=[&](Own& o){vkDestroyImageView(dev,o.v,nullptr);vkDestroyImage(dev,o.i,nullptr);o={};};
            for(auto& o:own)one(o.second);one(spare);for(auto& s:smp){vkDestroySampler(dev,s,nullptr);s=VK_NULL_HANDLE;}
            vkDestroyBuffer(dev,ubo,nullptr);vkDestroyDescriptorPool(dev,pool,nullptr);for(auto m:memory)vkFreeMemory(dev,m,nullptr);
        }
        pipes.clear();own.clear();memory.clear();ubo=VK_NULL_HANDLE;pool=VK_NULL_HANDLE;mapped=nullptr;h=nullptr;file.clear();file.shrink_to_fit();fresh=true;seen=0;last=-1;
        for(auto& s:real)s.clear();for(auto& s:mid)s.clear();
    }
};
}
