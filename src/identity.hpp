#pragma once
#include "rkfg_web.hpp"
#include "overlay/overlay.hpp"
#include <dirent.h>
#include <cstring>
namespace rkfg {
// Only fixed-format title IDs may reach the local status JSON.
inline bool validTitle(const std::string& id){
    if(id.size()!=9)return false;
    for(int i=0;i<4;i++)if(id[i]<'A'||id[i]>'Z')return false;
    for(int i=4;i<9;i++)if(id[i]<'0'||id[i]>'9')return false;
    return true;
}
class TitleHints{
    double next=0;
public:
    void poll(Control& c,double now){
        if(c.online||now<next)return;
        next=now+1;
#ifdef VK_EXAMPLE_PS5
        int pid=-1;std::string title;
        if(!overlay::running(pid,title)){c.detection=-1;return;} // no answer: what was known stays
        c.gamePid=pid>0?pid:0;c.appTitle=pid>0&&validTitle(title)?title:"";c.detection=!c.appTitle.empty();
#else
        const char* path="rkfg-state/titles";
        // Directory names are hints only. Never open another application's files.
        DIR* dir=opendir(path);
        c.appTitle.clear();c.detection=dir?0:-1;
        if(!dir)return;
        while(auto* item=readdir(dir)){
            std::string name=item->d_name;
            if(name.size()!=13||name[9]!='_')continue;
            if(name.find_first_not_of("0123456789",10)!=std::string::npos)continue;
            auto id=name.substr(0,9);
            if(!validTitle(id)||(id.compare(0,4,"PPSA")&&id.compare(0,4,"CUSA")))continue;
            if(!c.appTitle.empty()&&c.appTitle!=id){c.appTitle.clear();c.detection=3;break;}
            c.appTitle=id;c.detection=1;
        }
        closedir(dir);c.gamePid=c.detection==1?int(std::hash<std::string>{}(c.appTitle)>>34):c.detection==3?c.gamePid:0;
#endif
    }
};
}
