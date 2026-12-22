#include "fractal-vault-art.hpp"
#include "fractal-nested.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace fractal;
    std::size_t faces=0;
    for(auto kind:{Kind::Coast,Kind::Root,Kind::Waystone}){
        Anchor a{kind,{24,30,15},333};
        auto s=conform(a,[](double x,double z){return 30.+.32*(x-24)-.17*(z-15);});
        assert(s&&s->vault&&s->parts[s->count-1].relic);
        auto n=nest(*s);assert(n&&n->chamber.vault);
        for(auto site:{&*s,&n->chamber}){
            const auto& v=*site->vault;
            assert(v.contains({0,v.spring*.65,0}));
            assert(!v.contains({0,v.ceiling(0)+.001,0}));
            assert(!v.contains({v.halfX+.001,v.spring,0}));
            assert(v.north<0&&v.south>0&&v.endGap<v.halfX);
            const auto before=faces;
            vaultart::roofFaces(*site,[&](Vec a,Vec b,Vec c,Vec d,int,int,bool){
                for(auto p:{a,b,c,d}){
                    assert(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z));
                    assert(std::abs(p.x)<=v.halfX+1e-10);
                    assert(p.y>=v.spring-1e-10&&p.y<=v.spring+v.rise*1.06);
                    assert(p.z>=v.north-1e-10&&p.z<=v.south+1e-10);
                }
                ++faces;
            });
            assert(faces-before>450&&faces-before<550);
            // Walls collide exactly like the old Parts; walking through the
            // intended four doors never meets the newly introduced panels.
            const double y=(v.bottom+v.spring)*.5,t=v.thickness*.25;
            const auto intersects=[&](Vec p){
                Box b{p-Vec{t,t,t},p+Vec{t,t,t}};
                for(std::size_t i=site->count-(v.nested?10:9);i<site->count-1;++i)
                    if(site->parts[i].box.intersects(b))return true;
                return false;
            };
            for(int sign:{-1,1}){
                assert(!intersects({sign*(v.halfX-v.thickness*.5),y,0}));
                assert(intersects({sign*(v.halfX-v.thickness*.5),y,(v.south+v.sideGap)*.5}));
            }
            const double north=v.north+v.thickness*.5,south=v.south-v.thickness*.5;
            if(v.nested){
                assert(!intersects({v.halfX*.30,y,north}));
                assert(intersects({0,y,north}));
                assert(!intersects({0,y,south}));
                assert(!intersects({v.halfX*.81,y,south}));
                assert(intersects({v.halfX*.41,y,south}));
            }else for(double z:{north,south}){
                assert(!intersects({0,y,z}));
                assert(intersects({(v.halfX+v.endGap)*.5,y,z}));
            }
            for(auto slit:vaultart::slits(v))assert(vaultart::crack(*site,slit).y>v.spring);
        }
        for(std::size_t i=0;i<n->chamber.count;++i){
            const auto b=global(n->chamber,n->chamber.parts[i]);
            for(int axis:{0,1,2})assert(b.lo[axis]>=n->host.lo[axis]-1e-9&&b.hi[axis]<=n->host.hi[axis]+1e-9);
        }
    }
    std::cout<<"PASS 6 bounded vaults, "<<faces<<" roof spans, 27 open portals and colliding side panels; host bounds and relic identity intact\n";
}
