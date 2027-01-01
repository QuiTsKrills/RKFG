// SPDX-License-Identifier: GPL-3.0-or-later
// Built-in overlay first (renderer in SceShellUI), readings of another one as fallback.
// Only measure display flips. Never infer game simulation rate or generated frames.
#pragma once
#include "rkfg_web.hpp"
#include "store.hpp"
#include "overlay/include/overlay.hpp"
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
        if(c.online){c.displayFps=c.displayMs=c.displayLow=-1;next=0;}
        if(now<next&&c.ovlRequest<0)return;
        if(c.online&&now<check&&c.ovlRequest<0)return;
        check=now+1;
#ifdef VK_EXAMPLE_PS5
        const std::string root="/data/prefbar/"; // the other overlay: only one may draw
#else
        const std::string root="rkfg-state/prefbar/";
#endif
        auto status=readSmall((root+"status.kv").c_str());
        double age=double(time(nullptr))-number(status,"ts");
        c.otherOverlay=age>=0&&age<=4;
        // On a fresh start, take over the on/off choice made there.
        if(!prefSeen){
            prefSeen=true;
            auto v=number(readSmall((root+"prefbar.conf").c_str()),"overlay");
            if(!c.saved&&!c.ovlOn&&v>=0)c.ovlOn=v==1;
            unlink(RKDIR "/game-overlay.pending"); // left by versions before 0.3.9
        }
        if(c.ovlRequest>=0){c.ovlOn=c.ovlRequest==1;c.ovlRequest=-1;}
        if(c.online||now<next)return;
        next=now+1;
        double fps=c.otherOverlay&&number(status,"idle")==0?number(status,"fps"):-1;
        if(fps>0&&fps<=125){
            c.displayFps=fps;c.displayMs=1000/fps;c.displayLow=-1;
        }else{
            overlay::flips(c);
        }
    }
private:
    double check=0;bool prefSeen=false;
};
}
