#pragma once
#include "store.hpp"
#include <cerrno>
#ifdef EMBED_APP
#include "external/miniz/miniz.h"
extern "C" const unsigned char rkfgData[];
struct Asset {const char* path;unsigned offset,packed,size;}; // each file is one zlib stream
static const Asset assets[]={
#include "../out/table.inc"
};
static constexpr char root[]=RKDIR "/"
#include "../out/version.inc"
;
// A vezérlő kicsomagolja a saját fájljait. A konzol rendszeradatbázisához nem nyúl.
struct Bundle{
    unsigned i=0,pos=0;
    int fd=-1;
    mz_stream unzip{};bool unzipping=false;
    bool verify=false,upgrade=false;
    // The installed title's name, if it is an RKFG Test of ours; empty otherwise.
    static std::string titleOf(const std::string& meta){
        for(const char* must:{"\"titleId\": \"PPSA99317\"","\"contentId\": \"UP9000-PPSA99317_00-RKFGFRAMEGEN0001\""})
            if(meta.find(must)==std::string::npos)return {};
        const std::string key="\"titleName\": \"RKFG Test ";
        auto at=meta.find(key);if(at==std::string::npos)return {};
        at+=key.size()-10;auto end=meta.find('"',at);
        return end==std::string::npos||end-at>32?std::string():meta.substr(at,end-at);
    }
    static constexpr char ownTitle[]=
#include "../out/title.inc"
    ;
    // Only another version of our own app is moved aside; anything else is left alone.
    bool prior(){
        if(!existing(destination+"/sce_sys"))return false;
        struct stat st{};
        if(lstat((destination+"/eboot.bin").c_str(),&st)||!S_ISREG(st.st_mode))return false;
        auto m=open((destination+"/sce_sys/param.json").c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
        if(m<0)return false;
        char buf[8192];auto n=read(m,buf,sizeof buf);close(m);
        if(n<=0)return false;
        const auto title=titleOf(std::string(buf,size_t(n)));
        return !title.empty()&&title!=ownTitle;
    }
#ifdef VK_EXAMPLE_PS5
    const std::string library="/data/homebrew";
#else
    const std::string library=RKDIR "/homebrew";
#endif
    const std::string destination=library+"/PPSA99317";
    std::string folder,backup;
    ~Bundle(){if(fd>=0)close(fd);if(unzipping)mz_inflateEnd(&unzip);}
    bool existing(const std::string& p){
        struct stat st{};return !lstat(p.c_str(),&st)&&S_ISDIR(st.st_mode);
    }
    bool dir(const std::string& p){
        struct stat st{};
        return mkdir(p.c_str(),0755)==0||(lstat(p.c_str(),&st)==0&&S_ISDIR(st.st_mode));
    }
    void start(rkfg::Control& c){
        c.appState=-1;
        if(!dir(RKDIR)||!dir(root)||!dir(library))return;
        struct stat st{};
        if(lstat(destination.c_str(),&st)==0){
            if(!S_ISDIR(st.st_mode)){c.appState=-2;return;}
            upgrade=prior();verify=!upgrade;
        }else if(errno!=ENOENT)return;
        folder=verify?destination:std::string(root)+"/stage";
        c.appState=dir(folder)?2:-1;
    }
    // Rövid szeletekben dolgozunk, hogy a webes panel végig válaszoljon.
    void tick(rkfg::Control& c){
        if(c.appState!=2)return;
        c.installStep=2+i;
        if(i==sizeof(assets)/sizeof(assets[0])){
            if(verify){c.appState=1;return;}
            // Csak a már teljes új csomag kerül a figyelt könyvtárba.
            struct stat st{};
            c.appState=-2;
            if(upgrade){
                if(!prior())return;
                for(int k=1;k<100;++k){
                    backup=std::string(root)+"/previous"+(k>1?"-"+std::to_string(k):"");
                    if(lstat(backup.c_str(),&st)&&errno==ENOENT)break;
                    backup.clear();
                }
                if(backup.empty())return;
                if(rename(destination.c_str(),backup.c_str()))return;
            }else if(lstat(destination.c_str(),&st)==0||errno!=ENOENT)return;
            if(rename(folder.c_str(),destination.c_str())){
                if(upgrade)rename(backup.c_str(),destination.c_str());
                c.appState=-1;return;
            }
            c.appState=1;return;
        }
        auto& a=assets[i];
        if(fd<0){
            auto p=folder+"/"+a.path;
            for(size_t j=folder.size()+1;j<p.size();++j)
                if(p[j]=='/'&&!(verify?existing(p.substr(0,j)):dir(p.substr(0,j)))){c.appState=-1;return;}
            if(!verify&&unlink(p.c_str())&&errno!=ENOENT){c.appState=-1;return;}
            fd=open(p.c_str(),(verify?O_RDONLY:O_CREAT|O_EXCL|O_WRONLY)|O_NOFOLLOW,0755);
            struct stat st{};
            if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||(verify&&st.st_size!=a.size)){c.appState=verify?-2:-1;return;}
        }
        if(!unzipping){
            unzip={};unzip.next_in=rkfgData+a.offset;unzip.avail_in=a.packed;
            if(mz_inflateInit(&unzip)!=MZ_OK){c.appState=-1;return;}
            unzipping=true;
        }
        static unsigned char data[262144],disk[262144];
        const unsigned n=std::min(unsigned(sizeof data),a.size-pos);
        const bool last=pos+n==a.size;
        unzip.next_out=data;unzip.avail_out=n;
        const int state=mz_inflate(&unzip,MZ_SYNC_FLUSH);
        // The final call also checks the stream's own checksum.
        if(unzip.avail_out||(last?state!=MZ_STREAM_END:state!=MZ_OK)){c.appState=-1;errno=EILSEQ;return;}
        for(unsigned done=0;done<n;){
            auto got=verify?read(fd,disk+done,n-done):write(fd,data+done,n-done);
            if(got<0&&errno==EINTR)continue;
            if(got<=0){c.appState=-1;return;}
            done+=unsigned(got);
        }
        if(verify&&memcmp(disk,data,n)){c.appState=-2;errno=0;return;}
        pos+=n;
        if(last){
            mz_inflateEnd(&unzip);unzipping=false;
            if(close(fd))c.appState=-1;
            fd=-1;pos=0;++i;
        }
    }
};
#else
struct Bundle{void start(rkfg::Control&){} void tick(rkfg::Control&){}};
#endif
