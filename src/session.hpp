// RKFG • GPL-3.0-or-later. A saját Vulkan-forrás renderelő szálára.
#pragma once
#include "capture.hpp"
#include "rkfg_web.hpp"
namespace rkfg {
class Session {
    Client link;
    Renderer engine;
    Capture images;
    Settings active{};
    bool initialized=false;
    int error=0;
public:
    Control clock;
    // A kliens az OFF állapotban is küldjön statisztikát a kapcsolat felépítéséhez.
    bool report(Stats s,const uint8_t* completedSample=nullptr){
        s.scale=active.scale;s.work=active.engine==1?active.quality:0;
        s.modelMiB=int(engine.bytes/1048576);
        if(error)s.error=error;
        return link.update(s,completedSample);
    }
    const Settings& requested()const{return link.settings;}
    const Settings& current()const{return active;}
    bool resizeNeeded()const{
        auto& next=requested();
        return !initialized||active.scale!=next.scale||active.engine!=next.engine||
            (next.engine==1&&active.quality!=next.quality);
    }
    // Változó képméretnél előbb a forrásnak kell a célképeit átméreteznie.
    // Az előző GPU-munkát csak újrakonfiguráláskor kell teljesen lezárni.
    bool apply(VkDevice d,VkPhysicalDevice gpu,unsigned slots,const void* model,size_t modelBytes){
        auto next=requested();
        if(resizeNeeded()){
            if(!engine.configure(d,gpu,slots,next,model,modelBytes)){
                error=(next.engine==2||next.scale)?2:1;initialized=false;active={};return false;
            }
            images.reset();clock.oldRate=0;initialized=true;error=0;
        }
        active=next;clock.base=active.base;clock.target=active.target;
        clock.mode=active.engine==0?Mode::off:active.engine==2?Mode::fixed:Mode::adaptive;
        return true;
    }
    // A natív, illetve az FSR-rel már felskálázott eredeti kép átvétele.
    Capture& capture(){return images;}
    bool intermediate(VkCommandBuffer cmd,unsigned slot,VkImageView dst,float t){
        return initialized&&active.engine==1&&images.generate(engine,cmd,slot,dst,t);
    }
    Renderer& renderer(){return engine;}
    struct Filter{float fraction,sharp,guard,reserved,cut,dynamic;};
    Filter filter(float fraction,bool discontinuity=false)const{
        return {fraction,active.sharp*.01f,active.guard*.01f,0.f,
            !active.cut?0.f:discontinuity?2.f:1.f,float(active.dynamic)};
    }
};
}
