#include "../src/render.hpp"
#include "../src/platform.hpp"
#include "../src/world.hpp"
#include "../src/arboreal-mesh.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
// Compare the old reversed-triangle technique with the single two-sided
// draw, using the same OpenGL shader, light, camera and actual leaf geometry.
int main(int argc,char** argv){
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* window=SDL_CreateWindow("leaf smoke",0,0,480,320,platform::OpenGL|platform::Hidden);
    if(!window)throw std::runtime_error(SDL_GetError());
    auto context=SDL_GL_CreateContext(window);if(!context)throw std::runtime_error(SDL_GetError());
    {
        Renderer r("assets");Geometry shell,sprigs,old;
        const auto glError=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
        if(!glError)throw std::runtime_error("missing glGetError");
        arbor::mesh(shell,sprigs,{{0,0,0},{12,12,12}},[](Cell p){
            return length(p.v()-Vec{6,6,6})<4.5?int(Leaves):int(Air);
        },true);
        assert(sprigs.points.size()>0);
        for(std::size_t i=0;i<sprigs.points.size();i+=3){
            for(int j=0;j<3;++j)old.points.push_back(sprigs.points[i+j]);
            for(int j:{0,2,1}){auto v=sprigs.points[i+j];v.nx=-v.nx;v.ny=-v.ny;v.nz=-v.nz;old.points.push_back(v);}
        }
        Mesh both,single,tree;both.upload(old);single.upload(sprigs);tree.upload(shell);
        both.terrainSurface=single.terrainSurface=tree.terrainSurface=true;single.twoSidedLeaf=true;
        assert(both.vertices==2*single.vertices);
        View v;v.camera={-4,5,-9};v.forward=unit(Vec{6,6,6}-v.camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        v.ambient=.85;v.fog=70;v.forestLighting=true;
        for(bool optimized:{false,true}){
            r.start(v,480,320);if(r.beginCanopy(222)){
                assert(r.canopyIntersects({{0,0,0},{12,12,12}}));
                assert(!r.canopyIntersects({{1000,1000,1000},{1032,1064,1032}}));
                r.shadowTree(tree,{});r.endCanopy();
            }
            r.faceCulling(true);r.draw(tree);r.faceCulling(!optimized);r.draw(optimized?single:both);
            r.faceCulling(false);r.finishHud();r.settle();
            if(argc>1)r.screenshot(std::filesystem::path(argv[1])/(optimized?"single.ppm":"double.ppm"));
        }
        std::array<Geometry,3> shells,leaves,tips;
        const auto woodland=[](Cell p){
            if(p.y>=1&&p.y<7&&std::max(std::abs(p.x-6),std::abs(p.z-6))<=1)return int(Timber);
            return p.y>=5&&length(p.v()-Vec{6.,8.,6.})<4.1?int(Leaves):int(Air);
        };
        std::array<Mesh,3> trunks,blades,accents;
        for(int tier=0;tier<3;++tier){
            arbor::mesh(shells[tier],leaves[tier],{{0,0,0},{12,13,12}},woodland,true,
                        tier?&tips[tier]:nullptr,tier==2);
            trunks[tier].upload(shells[tier]);blades[tier].upload(leaves[tier]);accents[tier].upload(tips[tier]);
            trunks[tier].terrainSurface=blades[tier].terrainSurface=accents[tier].terrainSurface=true;
            blades[tier].twoSidedLeaf=accents[tier].twoSidedLeaf=true;
        }
        assert(accents[2].vertices>0&&accents[2].vertices<=2*blades[0].vertices);
        assert(leaves[1].points.size()!=leaves[2].points.size());
        v.camera={-1,4,-4};v.forward=unit(Vec{6,5.8,6}-v.camera);
        v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        for(int tier:{0,1,2,1}){
            r.graphics().detail=tier?3:1;
            r.start(v,480,320);
            // Match the rendered shell to its actual shadow caster, and
            // ensure changing the quality revision rebuilds the atlas.
            const auto revision=333u+unsigned(tier);
            if(!r.beginCanopy(revision))throw std::runtime_error("canopy quality did not invalidate atlas");
            r.shadowTree(trunks[tier],{});
            if(tier==2){r.shadowTree(blades[tier],{});r.shadowTree(accents[tier],{});}
            r.endCanopy();
            if(r.beginCanopy(revision))throw std::runtime_error("unchanged canopy atlas rebuilt");
            r.faceCulling(true);r.draw(trunks[tier]);
            r.faceCulling(false);r.draw(blades[tier]);
            if(tier)r.draw(accents[tier]);
            r.finishHud();r.settle();
            if(glError()!=0)throw std::runtime_error("GL error in open canopy witness");
            if(argc>1)r.screenshot(std::filesystem::path(argv[1])/
                std::array{"woodland-low.ppm","woodland-high.ppm","woodland-ultra.ppm"}[tier]);
        }
        // Fixed camera and leaf patch: only the optical tag can change
        // the center pixel. Illumination comes from behind and then in front.
        Geometry panel;
        panel.quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},Leaves,{1,1,1});
        Mesh plain,thin;plain.upload(panel);
        for(auto& point:panel.points)point.id+=.5f;
        thin.upload(panel);
        plain.terrainSurface=thin.terrainSurface=plain.twoSidedLeaf=thin.twoSidedLeaf=true;
        View optic;optic.camera={0,0,-4};optic.forward={0,0,1};
        optic.right={-1,0,0};optic.up={0,1,0};optic.ambient=.85f;optic.dayCycle=true;
        const auto readPixel=reinterpret_cast<void(*)(int,int,int,int,unsigned,unsigned,void*)>(
            SDL_GL_GetProcAddress("glReadPixels"));
        if(!readPixel)throw std::runtime_error("missing glReadPixels");
        const auto sample=[&](bool tag,bool back){
            optic.sun=unit(Vec{0,.41,back?.91:-.91});
            r.start(optic,480,320);r.faceCulling(false);
            r.draw(tag?thin:plain);r.finishHud();r.settle();
            std::array<unsigned char,4> pixel{};
            readPixel(240,160,1,1,0x1907,0x1401,pixel.data());
            return pixel;
        };
        const auto baseBack=sample(false,true),thinBack=sample(true,true);
        const auto baseFront=sample(false,false),thinFront=sample(true,false);
        std::cout<<"Leaf transmission green pigment "<<int(baseBack[1])<<" -> "<<int(thinBack[1])<<" backlit\n";
        assert(thinBack[1]>baseBack[1]+5&&thinBack[0]>=baseBack[0]&&baseFront==thinFront);
        std::cout<<"PASS: leaf vertices "<<both.vertices<<" -> "<<single.vertices
                 <<", conservative shadow culling, extra crown "<<accents[2].vertices/3<<" triangles\n";
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
}
