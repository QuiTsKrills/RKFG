// SPDX-License-Identifier: GPL-3.0-or-later
// Built-in overlay first (PUI renderer in SceShellUI), PrefBar 0.4.2 as fallback.
// Only measure display flips. Never infer game simulation rate or generated frames.
#pragma once
#include "rkfg_web.hpp"
#include "store.hpp"
#include "overlay/overlay.hpp"
#include <sys/types.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cerrno>
namespace rkfg {
class Display {

    double next=0;
    static std::string readSmall(const char *file){
        FILE* f=fopen(file,"rb");if(!f)return {};
        char buf[8193];size_t n=fread(buf,1,sizeof buf,f);
        bool ok=n<sizeof buf&&!ferror(f);fclose(f);
        return ok?std::string(buf,n):std::string{};
    }
    static size_t key(const std::string& data,const std::string& name){
        auto pos=data.find(name+"=");
        while(pos!=std::string::npos&&pos&&data[pos-1]!='\n')pos=data.find(name+"=",pos+1);
        return pos==std::string::npos?pos:pos+name.size()+1;
    }
    static double number(const std::string& data,const std::string& name){
        auto pos=key(data,name);if(pos==std::string::npos)return -1;
        const char* p=data.c_str()+pos;char* end=nullptr;
        double n=strtod(p,&end);
        return end!=p&&(*end==0||*end=='\n'||*end=='\r')&&std::isfinite(n)?n:-1;
    }
public:
    void tick(Control& c,double now){
        if(c.online){c.displayFps=c.displayMs=c.displayLow=-1;c.displaySource=0;next=0;}
        if(now<next&&c.prefRequest<0)return;
        if(c.online&&now<check&&c.prefRequest<0)return;
        check=now+1;
#ifdef VK_EXAMPLE_PS5
        const std::string root="/data/prefbar/";
#else
        const std::string root="rkfg-state/prefbar/";
#endif
        auto status=readSmall((root+"status.kv").c_str());
        double age=double(time(nullptr))-number(status,"ts");
        c.prefLive=age>=0&&age<=4;
        // On a fresh start, take over an existing PrefBar on/off choice.
        if(!prefSeen){
            prefSeen=true;
            auto v=number(readSmall((root+"prefbar.conf").c_str()),"overlay");
            if(!c.saved&&!c.prefEnabled&&v>=0)c.prefEnabled=v==1;
            unlink(RKDIR "/game-overlay.pending"); // left by versions before 0.3.9
        }
        if(c.prefRequest>=0){c.prefEnabled=c.prefRequest==1;c.prefRequest=-1;}
        if(c.online||now<next)return;
        next=now+1;
        double fps=c.prefLive&&number(status,"idle")==0?number(status,"fps"):-1;
        if(fps>0&&fps<=125){
            c.displaySource=2;c.displayFps=fps;c.displayMs=1000/fps;c.displayLow=-1;
        }else{
            overlay::flips(c);c.displaySource=c.displayFps>0?1:0;
        }
    }
private:
    double check=0;bool prefSeen=false;
};
}
