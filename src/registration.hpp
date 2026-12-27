#pragma once
#include "store.hpp"
#include <cerrno>
namespace rkfg {
// A ShadowMountPlus nyilvános forráslistája. Csak az RKFG saját elérési
// útját adjuk hozzá, más bejegyzést vagy szkennelési szabályt nem írunk át.
#ifdef VK_EXAMPLE_PS5
constexpr char smRoot[]="/data/shadowmount";
constexpr char otherApp[]="/data/etaHEN/games/PPSA99317";
#else
constexpr char smRoot[]=RKDIR "/shadowmount";
constexpr char otherApp[]=RKDIR "/etaHEN/games/PPSA99317";
#endif
inline int listApp(int& error){
    struct stat st{};
    error=0;
    if(lstat(otherApp,&st)==0)return -3;
    if(errno!=ENOENT&&errno!=ENOTDIR){error=errno;return -2;}
    if(lstat(smRoot,&st)<0){error=errno;return error==ENOENT?-1:-2;}
    if(!S_ISDIR(st.st_mode)){error=ENOTDIR;return -2;}
    const std::string path=std::string(smRoot)+"/manual.lst";
    const std::string target="/data/homebrew/PPSA99317";
    int fd=open(path.c_str(),O_RDWR|O_CREAT|O_APPEND|O_NOFOLLOW|O_NONBLOCK,0644);
    if(fd<0){error=errno;return -2;}
    struct Guard{int fd;~Guard(){close(fd);}} guard{fd};
    if(fstat(fd,&st)){error=errno;return -2;}
    if(!S_ISREG(st.st_mode)||st.st_nlink!=1||st.st_size<0||st.st_size>1048576){error=EINVAL;return -2;}
    std::string text(size_t(st.st_size),'\0');
    for(size_t n=0;n<text.size();){
        auto got=read(fd,text.data()+n,text.size()-n);
        if(got<0&&errno==EINTR)continue;
        if(got<=0){error=got<0?errno:EIO;return -2;}
        n+=got;
    }
    bool found=false;
    for(size_t i=0;i<text.size();){
        auto e=text.find('\n',i);if(e==std::string::npos)e=text.size();
        auto line=text.substr(i,e-i);i=e+1;
        line.erase(0,line.find_first_not_of(" \t"));
        if(line.empty()||line[0]=='#')continue;
        line.erase(line.find_last_not_of("/\r \t")+1);
        if(line==target)found=true;
        else if(line.ends_with("/PPSA99317"))return -3;
    }
    if(found)return 2;
    if(fstat(fd,&st)||st.st_size!=off_t(text.size())){error=EAGAIN;return -2;}
    std::string entry=(!text.empty()&&text.back()!='\n'?"\n":"")+target+"\n";
    auto n=write(fd,entry.data(),entry.size());
    if(n!=ssize_t(entry.size())){error=n<0?errno:EIO;return -2;}
    return 1;
}
}
