#include "dx-frame.hpp"
#include "dx-water-hlsl.hpp"
#include <cassert>
#include <iostream>

int main(){
    constexpr double tau=6.28318530717958647692;
    View v;
    v.camera={100000000.00043,22.6,-100000000.125};
    v.detailBody=std::pow(4.,-5.25);v.effectTime=284.75;v.fog=142.;v.dayCycle=true;
    v.sun=unit({.47,.62,.21});v.daylight=.86f;v.twilight=.14f;
    v.coastalOptics=true;v.weather.active=true;v.weather.shift=133.2;v.weather.overcast=.66;
    auto waves=waterframe::capture(v,3);
    assert(waterframe::valid(waves)&&waves.low[3]==1.f&&waves.curl[3]==2.f);
    assert(waves.control[0]==1024.f&&std::abs(waves.control[1]-.15625f)<.00001f&&waves.control[2]==1.);
    const double time=std::fmod(v.effectTime,1200.)*(tau/1200.);
    const auto exact=[&](double x,double z,int c){
        return std::remainder(v.camera.x*x+v.camera.z*z-time*c,tau);
    };
    const auto nominalLow=float(exact(5.7,2.8,953));
    assert(waves.low[2]==nominalLow);
    const auto capillaryExpected=float(std::remainder(std::remainder(v.camera.x,tau/(6.1*1024.))*6.1*1024.+
        std::remainder(v.camera.z,tau/(3.7*1024.))*3.7*1024.-time*4800,tau));
    assert(waves.ripple[0]==capillaryExpected);
    auto shifted=v;shifted.weather.shift+=77.;
    const auto drift=waterframe::capture(shifted,3);
    assert(waves.chop!=drift.chop&&waves.low==drift.low&&waves.ripple==drift.ripple&&waves.mist!=drift.mist);
    auto wrapped=v;wrapped.effectTime+=1200.;
    const auto loop=waterframe::capture(wrapped,3);
    assert(loop.chop==waves.chop&&loop.low==waves.low&&loop.ripple==waves.ripple);
    auto nearby=v;nearby.camera.x+=.00030;
    const auto local=waterframe::capture(nearby,3);
    assert(waves.ripple!=local.ripple&&float(v.camera.x)==float(nearby.camera.x));
    const auto low=waterframe::capture(v,1);
    assert(low.curl[3]==1.f&&low.control[2]==.65f&&low.low[2]==nominalLow&&low.weather[0]==0.f);
    v.submerged=true;
    const auto submerged=waterframe::capture(v,3);
    assert(waterframe::valid(submerged)&&submerged.weather[0]==0.f&&submerged.weather[1]==-submerged.control[3]&&
        submerged.fineCaustic[2]==float(exact(4.1,2.7,397))&&submerged.fineCaustic[3]==float(exact(-3.6,4.9,-953)));
    assert(submerged.mist[3]==0.f);
    v.verifiedSeaColumn=true;
    const auto verified=waterframe::capture(v,3);
    assert(waterframe::capture(v,2).mist[3]==-1.f&&waterframe::capture(v,2).curl[3]==2.f);
    assert(waterframe::valid(verified)&&verified.mist[3]==-1.f&&waterframe::capture(v,1).mist[3]==0.f);
    v.submerged=false;v.skyMode=2;v.daylight=.02f;v.sun=unit({.47,-.82,.21});
    const auto moon=waterframe::capture(v,3);
    assert(moon.lunar[1]>0.f&&moon.lunar[3]>.97f);
    v.coastalOptics=false;
    const auto dry=waterframe::capture(v,3);
    assert(dry.curl[3]==0.f);
    auto bad=waves;bad.control[0]=1048577.f;assert(!waterframe::valid(bad));
    bad=waves;bad.ripple[0]=3.5f;assert(!waterframe::valid(bad));
    bad=waves;bad.mist[1]=std::numeric_limits<float>::quiet_NaN();assert(!waterframe::valid(bad));
    bad=waves;bad.sun[2]=5.f;assert(!waterframe::valid(bad));
    std::cout<<"PASS water fields: three Low bands, six-wave weather offset, exact capped capillary, large-world micro phase, moon and submerged gates\n";
}
