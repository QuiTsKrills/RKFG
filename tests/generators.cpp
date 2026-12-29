// Runs the passes of FSR 3.1, or of LSFG 4 with the user's own file, on the PC's own Vulkan (Mesa's lavapipe will do) as the engine plans them: which image and buffer a
// pass uses is read back from the tables made for the PS5. A scene moves; the added frame must match the scene in between.
#include <volk.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
extern "C"{
#include "engine/src/fsr.h"
#include "engine/data/fsr.h"
#include "engine/src/lsfg.h"
#include "engine/src/any.h"
}
#define OK(x) do{VkResult r_=(x);if(r_){printf("%s:%d %d\n",__FILE__,__LINE__,r_);exit(1);}}while(0)
static VkDevice dev;static VkPhysicalDevice phys;static VkQueue queue;static VkCommandPool pool;
static uint32_t memory(uint32_t bits,VkMemoryPropertyFlags f){VkPhysicalDeviceMemoryProperties p;vkGetPhysicalDeviceMemoryProperties(phys,&p);for(uint32_t i=0;i<p.memoryTypeCount;i++)if(bits>>i&1&&(p.memoryTypes[i].propertyFlags&f)==f)return i;exit(2);}
struct Img{VkImage i;VkImageView v;uint32_t w,h;VkFormat f;uint32_t bpp;};struct Buf{VkBuffer b;VkDeviceSize n;uint8_t* p;};
static Buf buffer(VkDeviceSize n){Buf b{0,n,0};VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};c.size=n;c.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;OK(vkCreateBuffer(dev,&c,0,&b.b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b.b,&q);VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,0,q.size,memory(q.memoryTypeBits,6)};VkDeviceMemory m;OK(vkAllocateMemory(dev,&a,0,&m));OK(vkBindBufferMemory(dev,b.b,m,0));OK(vkMapMemory(dev,m,0,n,0,(void**)&b.p));memset(b.p,0,n);return b;}
static void run(const std::function<void(VkCommandBuffer)>& f){VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,0,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};VkCommandBuffer c;OK(vkAllocateCommandBuffers(dev,&a,&c));VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(c,&b));f(c);OK(vkEndCommandBuffer(c));VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};s.commandBufferCount=1;s.pCommandBuffers=&c;OK(vkQueueSubmit(queue,1,&s,0));OK(vkQueueWaitIdle(queue));vkFreeCommandBuffers(dev,pool,1,&c);}
static void barrier(VkCommandBuffer c){VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER,0,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};vkCmdPipelineBarrier(c,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,0,0,0);}
static Img image(uint32_t w,uint32_t h,VkFormat f,uint32_t bpp){Img g{0,0,w,h,f,bpp};VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};c.imageType=VK_IMAGE_TYPE_2D;c.format=f;c.extent={w,h,1};c.mipLevels=c.arrayLayers=1;c.samples=VK_SAMPLE_COUNT_1_BIT;c.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|(f==VK_FORMAT_R32_SFLOAT?0:VK_IMAGE_USAGE_STORAGE_BIT);OK(vkCreateImage(dev,&c,0,&g.i));VkMemoryRequirements q;vkGetImageMemoryRequirements(dev,g.i,&q);VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,0,q.size,memory(q.memoryTypeBits,0)};VkDeviceMemory m;OK(vkAllocateMemory(dev,&a,0,&m));OK(vkBindImageMemory(dev,g.i,m,0));VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=g.i;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=f;v.subresourceRange={1,0,1,0,1};OK(vkCreateImageView(dev,&v,0,&g.v));
 run([&](VkCommandBuffer c){VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.newLayout=VK_IMAGE_LAYOUT_GENERAL;b.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;b.image=g.i;b.subresourceRange={1,0,1,0,1};vkCmdPipelineBarrier(c,1,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&b);VkClearColorValue z{};VkImageSubresourceRange r{1,0,1,0,1};vkCmdClearColorImage(c,g.i,VK_IMAGE_LAYOUT_GENERAL,&z,1,&r);});return g;}
static void copy(Img& g,Buf& b,bool up){run([&](VkCommandBuffer c){VkBufferImageCopy r{};r.imageSubresource={1,0,0,1};r.imageExtent={g.w,g.h,1};if(up)vkCmdCopyBufferToImage(c,b.b,g.i,VK_IMAGE_LAYOUT_GENERAL,1,&r);else vkCmdCopyImageToBuffer(c,g.i,VK_IMAGE_LAYOUT_GENERAL,b.b,1,&r);barrier(c);});}
static std::vector<char> file(const std::string& p){FILE* f=fopen(p.c_str(),"rb");if(!f){printf("%s?\n",p.c_str());exit(1);}fseek(f,0,2);std::vector<char> v(size_t(ftell(f)));rewind(f);size_t n=fread(v.data(),1,v.size(),f);(void)n;fclose(f);return v;}
// the scene: a textured wall that slides and a nearer box that moves the other way, with a HUD on top (the game marks it in alpha)
static float noise(int x,int y){uint32_t h=uint32_t(x)*374761393u+uint32_t(y)*668265263u;h=(h^h>>13)*1274126177u;return float(h>>16&255)/255;}
static float smooth(float x,float y){int i=int(floorf(x)),j=int(floorf(y));float a=x-i,b=y-j;a=a*a*(3-2*a);b=b*b*(3-2*b);return (noise(i,j)*(1-a)+noise(i+1,j)*a)*(1-b)+(noise(i,j+1)*(1-a)+noise(i+1,j+1)*a)*b;}
static const float WALL=48,BOX=-64;
static bool box(float x,float y,float t){return fabsf(x-(2200+BOX*t))<330&&fabsf(y-1050)<300;}
static void pixel(float x,float y,float t,uint8_t* o){if(x>1700&&x<2100&&y>1900&&y<1960){o[0]=o[1]=o[2]=int(x/12)%2?255:20;o[3]=255;return;}bool b=box(x,y,t);float u=x-(b?BOX:WALL)*t,v=y;float n=.55f*smooth(u/61,v/61)+.3f*smooth(u/17,v/17)+.15f*smooth(u/7,v/7);o[0]=uint8_t(255*(b?.3f+.7f*n:n*.7f));o[1]=uint8_t(255*n*.8f);o[2]=uint8_t(255*(b?n*.3f:.2f+n*.6f));o[3]=0;}
static double psnr(const uint8_t* a,const uint8_t* b,int x0,int y0,int x1,int y1){double e=0;long n=0;for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)for(int c=0;c<3;c++){double d=a[(y*3840+x)*4+c]-b[(y*3840+x)*4+c];e+=d*d;n++;}return 10*log10(255*255/(e/n+1e-9));}
int main(int argc,char** argv){
 const std::string dir=argv[1];const bool lsfg=argc>3,plain=getenv("PLAIN");std::vector<char> own; // generators <SPIR-V folder> [folder for pictures] [lsfg4.bin, list of names]
 if(lsfg){own=file(argv[3]);assert(lsfg_open(own.data(),uint32_t(own.size()),3840,2160)==1);}
 OK(volkInitialize());VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.apiVersion=VK_API_VERSION_1_3;VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ic.pApplicationInfo=&ai;VkInstance in;OK(vkCreateInstance(&ic,0,&in));volkLoadInstance(in);uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&phys);VkPhysicalDeviceProperties pp;vkGetPhysicalDeviceProperties(phys,&pp);printf("%s\n",pp.deviceName);
 VkPhysicalDeviceFeatures ft;vkGetPhysicalDeviceFeatures(phys,&ft);float one=1;VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,0,0,0,1,&one};VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&q;dc.pEnabledFeatures=&ft;OK(vkCreateDevice(phys,&dc,0,&dev));volkLoadDevice(dev);vkGetDeviceQueue(dev,0,0,&queue);VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};OK(vkCreateCommandPool(dev,&pc,0,&pool));
 const int RW=2112,RH=1188;struct picture p;memset(&p,0,sizeof p);p.va=0x1000000000;p.game[0]=0x1100000000;p.game[1]=0x1110000000;p.extra=0x1120000000;p.extra2=0x1130000000;
 describe(p.from_game[VECTORS].words,0x1200000000,RW,RH,1,29,27);describe(p.from_game[DEPTH].words,0x1210000000,RW,RH,1,22,24);p.from_game[VECTORS].at=1;p.from_game[VECTORS].w=RW;p.from_game[VECTORS].h=RH;if(plain){p.plain=1;p.n=2;p.w=3840;p.h=2160;p.extra3=0x1140000000;}
 typedef std::pair<uint64_t,uint64_t> Key;std::map<Key,Img> images; // where and what: places are used again within a frame
 std::map<uint64_t,Buf> buffers;
 auto at=[&](const uint32_t* d){return uint64_t(d[0])<<8|uint64_t(d[1]&255)<<40;};
 auto end=[](const Key& k,const Img& g){return k.first+uint64_t((g.w*g.bpp+255)&~255u)*g.h;};
 auto get=[&](const uint32_t* d)->Img&{const Key a{at(d),uint64_t(d[1]>>8)<<32|d[2]};auto i=images.find(a);if(i!=images.end())return i->second;const uint32_t w=((d[2]&0xfff)<<2|d[1]>>30)+1,h=(d[2]>>14&0x3fff)+1,f=d[1]>>20&0x1ff;const std::map<uint32_t,std::pair<VkFormat,uint32_t>> F{{1,{VK_FORMAT_R8_UNORM,1}},{29,{VK_FORMAT_R16G16_SFLOAT,4}},{71,{VK_FORMAT_R16G16B16A16_SFLOAT,8}},{56,{VK_FORMAT_R8G8B8A8_UNORM,4}},{22,{VK_FORMAT_R32_SFLOAT,4}},{13,{VK_FORMAT_R16_SFLOAT,2}}};return images[a]=image(w,h,F.at(f).first,F.at(f).second);};
 VkSampler smp[4];for(int i=0;i<4;i++){VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};s.magFilter=s.minFilter=i&1?VK_FILTER_LINEAR:VK_FILTER_NEAREST;s.addressModeU=s.addressModeV=s.addressModeW=i&2?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;OK(vkCreateSampler(dev,&s,0,&smp[i]));}
 struct Prog{std::string name,kind;uint32_t at;};std::vector<Prog> progs;static const char* NAME[]={"luma","down","search","scale","of_clear","of_scatter","of_resolve","prep","skeys","swrite","down4","resolve","clear","up","hud0","hud1","any_field","any_fill","any_resolve"};if(lsfg){auto h=(lsfg_head*)own.data();FILE* nf=fopen(argv[4],"r");char nm[32];for(uint32_t i=0;i<h->programs;i++){const char* g=own.data()+sizeof*h+32+h->images*16+i*48;assert(fscanf(nf,"%31s",nm)==1);progs.push_back({nm,g+24,OFF_LSFG+*(uint32_t*)g});}fclose(nf);}
 else for(size_t i=0;i<sizeof FSR_PROGRAMS/sizeof*FSR_PROGRAMS;i++)progs.push_back({NAME[i],FSR_PROGRAMS[i].kind,uint32_t(OFF_FSR_CODE+FSR_PROGRAMS[i].offset)});const int NP=int(progs.size());struct Pipe{VkDescriptorSetLayout s;VkPipelineLayout l;VkPipeline p;};std::vector<Pipe> pipes(NP);
 auto type=[](char k){return k=='S'?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:k=='I'?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:k=='U'?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;};
 for(int i=0;i<NP;i++){auto code=file(dir+"/"+progs[i].name+".spv");VkShaderModuleCreateInfo m{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,0,0,code.size(),(uint32_t*)code.data()};VkShaderModule mod;OK(vkCreateShaderModule(dev,&m,0,&mod));std::vector<VkDescriptorSetLayoutBinding> b;for(uint32_t j=0;j<progs[i].kind.size();j++)b.push_back({j,type(progs[i].kind[j]),1,VK_SHADER_STAGE_COMPUTE_BIT,0});VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,0,0,uint32_t(b.size()),b.data()};OK(vkCreateDescriptorSetLayout(dev,&sl,0,&pipes[i].s));VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,0,0,1,&pipes[i].s};OK(vkCreatePipelineLayout(dev,&pl,0,&pipes[i].l));VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};c.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,0,0,VK_SHADER_STAGE_COMPUTE_BIT,mod,"main",0};c.layout=pipes[i].l;OK(vkCreateComputePipelines(dev,0,1,&c,0,&pipes[i].p));}
 std::vector<uint8_t> tables(FSR_TABLES_SIZE),blocks(FSR_BLOCKS_SIZE);std::vector<uint32_t> list(0x8000);fsr_out out{tables.data(),blocks.data()};std::vector<uint8_t> all4(LSFG_ROOM);if(lsfg)printf("programs and tables: %u KB of %u\n",make_lsfg_data(&p,all4.data())/1024,LSFG_ROOM/1024);
 Buf stage=buffer(3840*2160*4);
 auto frame=[&](float t){std::vector<uint8_t> v(3840*2160*4);for(int y=0;y<2160;y++)for(int x=0;x<3840;x++)pixel(x+.5f,y+.5f,t,&v[(y*3840+x)*4]);return v;};
 auto half=[](float f){uint32_t b;memcpy(&b,&f,4);uint32_t s=b>>16&0x8000;int e=int(b>>23&255)-112;if(e<=0)return uint16_t(s);return uint16_t(s|uint32_t(e)<<10|(b>>13&1023));};
 // the frame's buffers: as in the engine, tags first set by fsr_start
 auto buf=[&](uint64_t a,uint32_t size)->Buf&{auto i=buffers.find(a);if(i==buffers.end()){i=buffers.emplace(a,buffer(size)).first;if(a==p.va+OFF_FSR_TAGS)fsr_start((uint32_t*)i->second.p);}return i->second;};
 bool good=true;
 std::vector<uint8_t> own2(FSR_ANY_DATA);uint32_t off2=0;if(plain){const uint32_t n2=fsr_any_data(&p,own2.data(),&off2);assert(n2);printf("tables: %u KB\n",n2/1024);}
 static const std::vector<float> TIMES_OF[]={{},{.5f},{2/3.f},{1/3.f,2/3.f},{.25f,.75f},{.25f,.5f,.75f}};
 for(int plan=1;plan<=(plain?5:2);plan++)for(int f=0;f<4;f++){const int added=plain?int(TIMES_OF[plan].size()):plan;
  const int k=f&1;const float now=float(f);auto real=frame(now);uint32_t d[8];describe(d,p.game[k],3840,2160,1,56,27);memcpy(stage.p,real.data(),real.size());copy(get(d),stage,true);
  {uint16_t* v=(uint16_t*)stage.p;const float k4=RW/3840.f;for(int y=0;y<RH;y++)for(int x=0;x<RW;x++){const bool b=box((x+.5f)/k4,(y+.5f)/k4,now);v[(y*RW+x)*2]=half(-(b?BOX:WALL)*k4);v[(y*RW+x)*2+1]=0;}copy(get(p.from_game[VECTORS].words),stage,true);}
  {float* v=(float*)stage.p;const float k4=RW/3840.f;for(int y=0;y<RH;y++)for(int x=0;x<RW;x++)v[y*RW+x]=box((x+.5f)/k4,(y+.5f)/k4,now)?.02f:.004f;copy(get(p.from_game[DEPTH].words),stage,true);}
  uint32_t at_=0;any_list al{};const uint32_t words=plain?make_fsr_any(&p,list.data(),k,plan,&al):lsfg?make_lsfg(&p,list.data(),k,k,added):make_fsr(&p,list.data(),&out,k,added,&at_);assert(words&&words*4<=LIST_BYTES);if(f==0)printf("list: %u words\n",words);if(plain)for(uint32_t q=0;q<al.spots;q++)list[al.at[q]]=al.base[q]+uint32_t(k*2+(k^1))*al.size[q];((uint32_t*)buf(p.va+OFF_FSR_TAGS,1024).p)[240]=uint32_t(4+f+plan*100);
  int passes=0,lost=0;uint32_t waits=0;
  std::vector<VkDescriptorPool> pools;run([&](VkCommandBuffer c){uint32_t code=0;for(uint32_t i=0;i+20<words;i++){ // the list says what runs: its table and its size
    if(list[i]==0xc0004600u&&list[i+1]==0x407u){waits++;barrier(c);continue;}
    if(list[i]==0xc0027600u&&list[i+1]==(0xb830-0xb000)/4){code=uint32_t(((uint64_t(list[i+3])<<32|list[i+2])<<8)-p.va);continue;}
    uint32_t lo,go;if(list[i]==0xc0037600u&&list[i+1]==(0xb900-0xb000)/4)lo=list[i+4],go=i+5;else if(list[i]==0xc0017600u&&list[i+1]==(0xb908-0xb000)/4)lo=list[i+2],go=i+3;else continue;
    const uint64_t t=(p.va&~0xffffffffull)|lo;const uint64_t from=lsfg?OFF_LSFG:plain?off2:OFF_FSR_TABLES,room=lsfg?LSFG_ROOM:plain?uint32_t(FSR_ANY_DATA):FSR_TABLES_SIZE;if(t<p.va+from||t>=p.va+from+room)continue;
    const uint32_t*tb=(uint32_t*)((lsfg?all4.data():plain?own2.data():tables.data())+(t-p.va-from));int prog=0;while(progs[prog].at!=code)assert(++prog<NP);const char* kind=progs[prog].kind.c_str();assert(list[go]==0xc0031500u);const uint32_t gx=list[go+1],gy=list[go+2];passes++;
    VkDescriptorPoolSize ps[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,20},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,8},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,2},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4}};VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,0,0,1,4,ps};VkDescriptorPool dp;OK(vkCreateDescriptorPool(dev,&pi,0,&dp));pools.push_back(dp);VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,0,dp,1,&pipes[prog].s};VkDescriptorSet ds;OK(vkAllocateDescriptorSets(dev,&da,&ds));
    const int count=int(strlen(kind));for(int j=0;j<count;j++){const uint32_t* e=tb+table_place(kind,count,j)/4;const char kd=kind[j];VkDescriptorImageInfo ii{};VkDescriptorBufferInfo bi{};VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,ds,uint32_t(j),0,1,type(kd),&ii,&bi,0};
      if(kd=='S'||kd=='I'){if(!e[1])continue;Img& g2=get(e);if(kd=='I'&&lsfg&&at(e)<p.game[0]){ // whatever else lay there is lost
        const uint64_t a0=at(e),a1=a0+uint64_t((g2.w*g2.bpp+255)&~255u)*g2.h;for(auto& o:images)if(o.second.i!=g2.i&&o.first.first<a1&&end(o.first,o.second)>a0){VkClearColorValue z{{.7f,.3f,.9f,.1f}};VkImageSubresourceRange rr{1,0,1,0,1};vkCmdClearColorImage(c,o.second.i,VK_IMAGE_LAYOUT_GENERAL,&z,1,&rr);lost++;}}
        ii={kd=='S'?smp[((e[22]>>20&3)?1:0)+((e[20]&7)==6?2:0)]:0,g2.v,VK_IMAGE_LAYOUT_GENERAL};}
      else{const uint64_t a=uint64_t(e[1]&0xffff)<<32|e[0];if(!e[2]){bi={buf(1,256).b,0,256};}else{Buf& b=buf(a,e[2]);if(kd=='U')memcpy(b.p,lsfg?all4.data()+(a-p.va-OFF_LSFG):plain?own2.data()+(a-p.va-off2):blocks.data()+(a-p.va-OFF_FSR_BLOCKS),e[2]);bi={b.b,0,e[2]};}}
      vkUpdateDescriptorSets(dev,1,&w,0,0);}
    vkCmdBindPipeline(c,VK_PIPELINE_BIND_POINT_COMPUTE,pipes[prog].p);vkCmdBindDescriptorSets(c,VK_PIPELINE_BIND_POINT_COMPUTE,pipes[prog].l,0,1,&ds,0,0);vkCmdDispatch(c,gx,gy,1);}barrier(c);});for(auto d:pools)vkDestroyDescriptorPool(dev,d,0);
  for(int g=0;g<added;g++){uint32_t x[8];describe(x,g>1?p.extra3:g?p.extra2:p.extra,3840,2160,1,56,27);copy(get(x),stage,false);const float t=now-1+(plain?TIMES_OF[plan][g]:added==1?.5f:g?2/3.f:1/3.f);auto want=frame(t),before=frame(now-1);
   const double all=psnr(stage.p,want.data(),200,60,3640,1860),b0=psnr(stage.p,want.data(),1700,700,2700,1400),hud=psnr(stage.p,want.data(),1700,1900,2100,1960),still=psnr(before.data(),want.data(),200,60,3640,1860);
   printf("%d added, frame %d, %.2f: %d passes, %u waits, whole %.1f dB, box %.1f, HUD %.1f (the frame before: %.1f)\n",added,f,t,passes,waits,all,b0,hud,still);
   if(f>=2&&(all<still+(plain?5:6)||(hud<30&&!lsfg)))good=false;
   if(f==3&&argc>2){FILE* o=fopen((std::string(argv[2])+"/added"+std::to_string(added)+std::to_string(g)+".raw").c_str(),"wb");fwrite(stage.p,1,3840*2160*4,o);fclose(o);}}
 }
 puts(good?"picture OK":"picture BAD");return !good;}
