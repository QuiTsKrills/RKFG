#pragma once
#include "rkfg_web.hpp"
#include <cstring>
namespace rkfg {
// Csak felhasználói értékek. Futási állapotot, statisztikát nem mentünk.
struct Profile {
    int mode,fsr,base,target,quality,upscale,aq,sharp,guard,dynamic,cut,reserved,low,mini;
    static Profile get(const Control& c){
        return {int(c.mode),c.fsr,c.base,c.target,c.quality,c.upscale,c.aq,c.sharp,c.guard,c.dynamic,c.cut,0,c.low,c.mini};
    }
    bool operator==(const Profile&)const=default;
    bool valid()const{
        auto bit=[](int x){return x==0||x==1;};
        return mode>=0&&mode<=2&&bit(fsr)&&(!fsr||mode==1)&&
         (base==30||base==40||base==60)&&(target==60||target==90||target==120)&&
         (!quality||quality==540||quality==720||quality==900||quality==1080||quality==1440)&&upscale>=0&&upscale<=3&&
         bit(aq)&&(!aq||upscale)&&sharp>=0&&sharp<=100&&guard>=0&&guard<=100&&
         bit(dynamic)&&bit(cut)&&bit(reserved)&&bit(low)&&bit(mini);
    }
    void apply(Control& c)const{
        if(!valid()||*this==get(c))return;
        if(mode!=int(c.mode)||fsr!=c.fsr||base!=c.base||target!=c.target||quality!=c.quality)c.resetMeter();
        if(quality!=c.quality&&!quality)c.autoStart();
        c.mode=Mode(mode);c.fsr=fsr;c.base=base;c.target=target;c.quality=quality;c.upscale=upscale;
        c.aq=aq;c.sharp=sharp;c.guard=guard;c.dynamic=dynamic;c.cut=cut;c.low=low;c.mini=mini;
        c.failed=c.amdError=false;
    }
};
static_assert(sizeof(Profile)==56);
}
