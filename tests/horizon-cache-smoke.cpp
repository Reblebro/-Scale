#include "../src/settlement.hpp"
#include "../src/horizon-performance.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
static void check(bool value){if(!value)throw std::runtime_error("Horizon invariant failed");}
int main(){
    using T=settlement::Territories;
    for(const auto seed:{1ULL,341ULL,0x9abcdef0123ULL})for(const Vec focus:{T::NoFocus,Vec{.5,0,-.75},Vec{-27.2,0,13.1}}){
        for(int v=0;v<T::VillageCount;++v){
            const auto p=T::origin(v,seed,focus),q=T::uncachedOrigin(v,seed,focus);
            check(p.x==q.x && p.y==q.y && p.z==q.z);
        }
    }
    // Identical scenario for cached and preoptimization reference builds.
    const auto start=std::chrono::steady_clock::now();
    double checksum=0;
    constexpr int rounds=30000;
    for(int i=0;i<rounds;++i){
        const auto seed=std::uint64_t(42+i/10000);
        const Vec focus{.5,0,-.75};
        for(int village=0;village<T::VillageCount;++village){
            const auto p=T::chest(village,seed,focus);
            checksum+=p.x+p.y+p.z;
            if(T::district(village))checksum+=T::roadPoint(village,double(i%180)/180,seed,focus).y;
        }
    }
    std::cout<<std::setprecision(17)<<"checksum="<<checksum<<" elapsed_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<"\n";
    horizon::PoseSlots<3> slots;
    int oldUploads=0,newUploads=0,last=-1;double oldTick=-1;
    for(int frame=0;frame<120;++frame)for(int guard=0;guard<3;++guard){
        double tick=frame/3;
        if(last!=guard || oldTick!=tick){++oldUploads;last=guard;oldTick=tick;}
        if(slots.select(guard,tick).upload)++newUploads;
    }
    check(oldUploads==360 && newUploads==120);
    slots.reset();check(slots.select(0,0).upload);check(!slots.select(0,0).upload);
    std::cout<<"pose_uploads_old="<<oldUploads<<" pose_uploads_new="<<newUploads<<"\n";
}
