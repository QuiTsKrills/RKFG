#pragma once
#include "store.hpp"
#include <cerrno>
#ifdef EMBED_APP
extern "C" const unsigned char rkfgData[];
struct Asset {const char* path;unsigned offset,size;};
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
    bool verify=false,upgrade=false;
    const std::string backup=std::string(root)+"/previous";
    // Csak az ismert 0.3.4 metaadatot és alkalmazásméretet fogadjuk el.
    bool prior(){
        if(!existing(destination+"/sce_sys"))return false;
        struct stat st{};
        if(lstat((destination+"/eboot.bin").c_str(),&st)||!S_ISREG(st.st_mode)||st.st_size!=27279117)return false;
        static constexpr char meta[]=R"PREV({
  "ageLevel": {
    "default": 0
  },
  "applicationCategoryType": 0,
  "applicationDrmType": "free",
  "attribute": 0,
  "attribute2": 0,
  "attribute3": 524352,
  "conceptId": "99317",
  "contentBadgeType": 1,
  "contentId": "UP9000-PPSA99317_00-RKFGFRAMEGEN0001",
  "contentVersion": "01.000.003",
  "downloadDataSize": 256,
  "gameIntent": {
    "permittedIntents": [
      {
        "intentType": "launchActivity"
      }
    ]
  },
  "kernel": {
    "flexibleMemorySize": 1073741824
  },
  "localizedParameters": {
    "defaultLanguage": "en-US",
    "en-US": {
      "titleName": "RKFG Test 0.3.4"
    }
  },
  "masterVersion": "01.00",
  "pubtools": {
    "creationDate": "2026-10-10 00:00:00",
    "loudnessSnd0": "-28.00",
    "toolVersion": "2.00"
  },
  "requiredSystemSoftwareVersion": "0x0000000000000000",
  "sdkVersion": "0x0000000000000000",
  "titleId": "PPSA99317",
  "versionFileUri": ""
}
)PREV";
        auto m=open((destination+"/sce_sys/param.json").c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
        if(m<0)return false;
        char buf[sizeof(meta)]{};
        auto n=read(m,buf,sizeof buf);close(m);
        return n==sizeof(meta)-1&&!memcmp(meta,buf,sizeof(meta)-1);
    }
#ifdef VK_EXAMPLE_PS5
    const std::string library="/data/homebrew";
#else
    const std::string library=RKDIR "/homebrew";
#endif
    const std::string destination=library+"/PPSA99317";
    std::string folder;
    ~Bundle(){if(fd>=0)close(fd);}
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
                if(!prior()||lstat(backup.c_str(),&st)==0||errno!=ENOENT)return;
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
        const unsigned n=std::min(262144u,a.size-pos);
        auto data=rkfgData+a.offset+pos;
        if(verify){
            static unsigned char buf[262144];
            unsigned done=0;
            while(done<n){
                auto got=read(fd,buf+done,n-done);
                if(got<0&&errno==EINTR)continue;
                if(got<=0){c.appState=-1;return;}
                done+=unsigned(got);
            }
            if(memcmp(buf,data,n)){c.appState=-2;errno=0;return;}
        }else{
            unsigned done=0;
            while(done<n){
                auto written=write(fd,data+done,n-done);
                if(written<0&&errno==EINTR)continue;
                if(written<=0){c.appState=-1;return;}
                done+=unsigned(written);
            }
        }
        pos+=n;
        if(pos==a.size){if(close(fd))c.appState=-1;fd=-1;pos=0;++i;}
    }
};
#else
struct Bundle{void start(rkfg::Control&){} void tick(rkfg::Control&){}};
#endif
