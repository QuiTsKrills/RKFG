#pragma once
#include "rkfg_web.hpp"
#include <cstring>
namespace rkfg {
// Csak felhasználói értékek. Futási állapotot, statisztikát nem mentünk.
struct Profile {
    int mode,fsr,base,target,quality,upscale,aq,sharp,guard,dynamic,cut,reserved,low,unused,overlay;
    // target: 60, 90 or 120, for Fixed 2, 3 or 4 times 30. low: bit 0 low latency, bit 1 Force 120 Hz, bit 2 since 0.8.9 (Fixed was always 2x before)
    // reserved: 1 only marks files from 0.3.x; 2 to 4: motion blur
    // Bit 0: on, bits 1-2: corner, bit 4: this layout, bits 5-6: size, bit 7: since 0.3.9.1, bits 8+: readings.
    // Files from 0.3.6 hold 0 or 1; 0.3.7 used bit 3 for "FPS only".
    static int packOverlay(const Control& c){return (c.ovlOn?1:0)|c.ovlCorner<<1|16|128|c.ovlSize<<5|c.ovlItems<<8;}
    static bool overlayOK(int v){return v>=0&&(v<16||((v&16)&&!(v&8)&&(v>>5&3)<3&&v>>8<=ovlAll));}
    // The app and the controller only exchange the on/off bit.
    Profile withSwitch(const Control& c)const{Profile p=*this;p.overlay=(packOverlay(c)&~1)|(overlay&1);return p;}
    static Profile get(const Control& c){
        return {int(c.mode),c.generator(),c.base,c.target,c.quality,c.upscale,c.aq,c.sharp,c.guard,c.dynamic,c.cut,c.blur?c.blur+1:0,c.low|c.force120<<1|4,0,packOverlay(c)};
    }
    bool operator==(const Profile&)const=default;
    bool valid()const{
        auto bit=[](int x){return x==0||x==1;};
        return mode>=0&&mode<=2&&fsr>=0&&fsr<=2&&(!fsr||mode!=0)&&
         (base==30||base==40||base==60)&&target>=30&&target<=120&&
         (!quality||quality==540||quality==720||quality==900||quality==1080||quality==1440)&&upscale>=0&&upscale<=3&&
         bit(aq)&&(!aq||upscale)&&sharp>=0&&sharp<=100&&guard>=0&&guard<=100&&
         bit(dynamic)&&bit(cut)&&reserved>=0&&reserved<=4&&low>=0&&low<=7&&bit(unused)&&overlayOK(overlay);
    }
    void apply(Control& c)const{
        if(!valid()||*this==get(c))return;
        if(mode!=int(c.mode)||fsr!=c.generator()||base!=c.base||target!=c.target||quality!=c.quality)c.resetMeter();
        if(quality!=c.quality&&quality==0)c.autoStart();
        c.mode=Mode(mode);c.setGenerator(fsr);c.base=base;c.target=!(low&4)&&mode<2?60:target>90?120:target>60?90:60;c.quality=quality==1440?0:quality;c.upscale=upscale;
        c.aq=aq;c.sharp=sharp;c.setGuard(guard);c.dynamic=dynamic;c.blur=reserved>1?reserved-1:0;c.low=low&1;c.force120=low>>1&1;c.ovlOn=overlay&1;c.ovlCorner=overlay>>1&3;if(overlay<16){c.ovlSize=0;c.ovlItems=overlay&8?ovlBasic:ovlUsual;}else{c.ovlSize=overlay>>5&3;c.ovlItems=overlay>>8;if(!(overlay&128))c.ovlItems&=ovlUsual;}
        c.failed=c.amdError=false;
    }
};
static_assert(sizeof(Profile)==60);
}
