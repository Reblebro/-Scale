#pragma once
#include "vr-selection.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstdio>
#include <cstdint>
#ifndef SCALE_LEVIATHAN_REFERENCE_NO_SAVE
#include <unistd.h>
#endif

namespace scalevr {
inline constexpr int GridSide=2*TerrainRadius, GridStride=GridSide+1;
inline constexpr int MaxEdit=8, MaxStack=4, BlockCost=4;
inline constexpr int WorldPageSide=8, WorldPagesPerSide=GridSide/WorldPageSide;
static_assert(GridSide%WorldPageSide==0);
inline constexpr int WorldPageCount=WorldPagesPerSide*WorldPagesPerSide;
inline constexpr int worldPageForCell(int id){
    return (id/GridSide/WorldPageSide)*WorldPagesPerSide+(id%GridSide/WorldPageSide);
}
struct LabWorld {
    std::array<double,GridStride*GridStride> base{};
    std::array<int,GridStride*GridStride> edits{};
    std::array<int,GridSide*GridSide> blocks{};
    std::vector<TerrainVertex> terrain,structures;
    std::vector<int> dirtyCells,dirtyBlocks;
    int resources=0;
    bool structuresDirty=true,saveDirty=false;
    std::uint64_t saveGeneration=0;
    // Runtime-only invalidation, separate from durable save sequence.
    // A seam edit touches both owning pages through refresh().
    std::array<std::uint64_t,WorldPageCount> pageGeneration{};
    std::uint64_t loadGeneration=0;
    bool streamed=false;
    explicit LabWorld(bool lazy=false):terrain(lazy?0:GridSide*GridSide*6),streamed(lazy){
        for(int z=0;z<GridStride;++z)for(int x=0;x<GridStride;++x)
            base[z*GridStride+x]=ground(x-TerrainRadius,z-TerrainRadius);
        if(!streamed)for(int z=0;z<GridSide;++z)for(int x=0;x<GridSide;++x)refresh(x,z,false);
    }
    static bool cellValid(int x,int z){return x>=0&&x<GridSide&&z>=0&&z<GridSide;}
    static bool interior(Vec p){return finite(p)&&std::abs(p.x)<TerrainRadius-1&&std::abs(p.z)<TerrainRadius-1;}
    double elevation(int x,int z)const{int i=z*GridStride+x;return base[i]+edits[i]*.25;}
    TerrainRoof roof(int x,int z)const{
        return {{elevation(x,z),elevation(x+1,z),elevation(x+1,z+1),elevation(x,z+1)},
                double(x-TerrainRadius),double(z-TerrainRadius),1};
    }
    std::optional<double> height(Vec p)const{
        if(!interior(p))return {};
        return roof(int(std::floor(p.x))+TerrainRadius,int(std::floor(p.z))+TerrainRadius).height(p.x,p.z);
    }
    static std::array<TerrainVertex,6> meshForRoof(TerrainRoof r,int x,int z){
        std::array<TerrainVertex,6> result{};
        int offset=0;auto v=r.vertices();
        float variation=.88f+.12f*float(natural::hash(x,z,LabSeed,19)&255)/255.f;
        for(auto f:TerrainRoof::faces){
            float light=float(std::clamp(.55+.45*dot(unit(cross(v[f[1]]-v[f[0]],v[f[2]]-v[f[0]])),unit({.4,1,.3})),.35,1.));
            for(int j:f){auto p=v[j];result[offset++]={float(p.x),float(p.y),float(p.z),.18f*light*variation,.40f*light*variation,.16f*light*variation};}
        }
        return result;
    }
    std::array<TerrainVertex,6> cellMesh(int x,int z)const{
        return cellValid(x,z)?meshForRoof(roof(x,z),x,z):std::array<TerrainVertex,6>{};
    }
    void refresh(int x,int z,bool dirty=true){
        if(!cellValid(x,z))return;
        int i=z*GridSide+x;
        if(!streamed){auto v=cellMesh(x,z);std::copy(v.begin(),v.end(),terrain.begin()+i*6);}
        if(dirty){dirtyCells.push_back(i);++pageGeneration[worldPageForCell(i)];}
    }
    bool edit(Vec p,int delta,Vec head){
        if(!interior(p)||!finite(head)||(delta!=1&&delta!=-1))return false;
        int x=int(std::lround(p.x))+TerrainRadius,z=int(std::lround(p.z))+TerrainRadius;
        if(x<=0||z<=0||x>=GridSide||z>=GridSide||std::hypot(x-TerrainRadius-head.x,z-TerrainRadius-head.z)<2.5)return false;
        int i=z*GridStride+x;
        if(std::abs(edits[i]+delta)>MaxEdit||resources-delta<0)return false;
        for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=0;++dx)
            if(blocks[(z+dz)*GridSide+x+dx])return false;
        edits[i]+=delta;resources-=delta;saveDirty=true;++saveGeneration;
        for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=0;++dx)refresh(x+dx,z+dz);
        return true;
    }
    Box blockBox(int x,int z)const{
        double y=roof(x,z).high();
        return {{double(x-TerrainRadius)+.1,y,double(z-TerrainRadius)+.1},
                {double(x-TerrainRadius)+.9,y+blocks[z*GridSide+x]*.65,double(z-TerrainRadius)+.9}};
    }
    std::optional<std::pair<int,double>> hitBlock(Vec from,Vec direction,double reach)const{
        if(!finite(from)||!finite(direction)||!std::isfinite(reach)||reach<=0)return {};
        direction=unit(direction);if(length(direction)<.5)return {};
        std::optional<std::pair<int,double>> hit;
        for(int i=0;i<int(blocks.size());++i)if(blocks[i]){
            auto b=blockBox(i%GridSide,i/GridSide);
            double t=rayBox(from,direction,b.lo,b.hi,reach);
            if(t<=reach&&(!hit||t<hit->second))hit={{i,t}};
        }
        return hit;
    }
    bool build(int i,int delta,Vec head){
        if(i<0||i>=int(blocks.size())||(delta!=1&&delta!=-1)||!finite(head))return false;
        int x=i%GridSide,z=i/GridSide;
        if(x<1||z<1||x>=GridSide-1||z>=GridSide-1)return false;
        if(std::hypot(x-TerrainRadius+.5-head.x,z-TerrainRadius+.5-head.z)<2.5)return false;
        auto r=roof(x,z);
        if(r.high()-r.low()>.5||blocks[i]+delta<0||blocks[i]+delta>MaxStack||resources-BlockCost*delta<0)return false;
        blocks[i]+=delta;resources-=BlockCost*delta;dirtyBlocks.push_back(i);++pageGeneration[worldPageForCell(i)];structuresDirty=saveDirty=true;++saveGeneration;return true;
    }
    bool landing(Vec p)const{
        if(!interior(p))return false;
        int x=int(std::floor(p.x))+TerrainRadius,z=int(std::floor(p.z))+TerrainRadius;
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
            if(!cellValid(x+dx,z+dz)||blocks[(z+dz)*GridSide+x+dx])return false;
            auto r=roof(x+dx,z+dz);if(r.high()-r.low()>.5)return false;
        }
        return true;
    }
    // Only visit terrain cells under the finite ray's horizontal bounds.
    // Each row uses the exact rendered triangles and original triangle order.
    std::optional<SurfaceHit> terrainRay(Vec from,Vec direction,double reach)const{
        if(!finite(from)||!finite(direction)||!std::isfinite(reach)||reach<=0)return {};
        const auto magnitude=length(direction);
        if(!std::isfinite(magnitude)||magnitude<1e-9)return {};
        const Vec end=from+direction/magnitude*reach;
        if(!finite(end))return {};
        constexpr double edge=TerrainRadius;
        auto cell=[=](double p){return std::clamp(int(std::floor(std::clamp(p,-edge,edge)))+TerrainRadius,0,GridSide-1);};
        const int x0=cell(std::min(from.x,end.x)-1e-7),x1=cell(std::max(from.x,end.x)+1e-7);
        const int z0=cell(std::min(from.z,end.z)-1e-7),z1=cell(std::max(from.z,end.z)+1e-7);
        std::optional<SurfaceHit> nearest;
        for(int z=z0;z<=z1;++z){
            const auto start=std::size_t((z*GridSide+x0)*6);
            // Reconstruct only intersected cells when no full CPU mesh exists.
            // Stable row order preserves exact hit indices and tie behavior.
            std::array<TerrainVertex,GridSide*6> scratch{};
            std::span<const TerrainVertex> row;
            if(streamed){
                for(int x=x0;x<=x1;++x){auto v=cellMesh(x,z);std::copy(v.begin(),v.end(),scratch.begin()+(x-x0)*6);}
                row=std::span<const TerrainVertex>(scratch).first((x1-x0+1)*6);
            }else row=std::span<const TerrainVertex>(terrain).subspan(start,(x1-x0+1)*6);
            auto hit=selectTerrain(row,from,direction,reach);
            if(hit&&(!nearest||hit->distance<nearest->distance)){
                hit->triangle+=start/3;nearest=hit;
            }
        }
        return nearest;
    }
    std::optional<SurfaceHit> teleportTarget(Vec from,Vec direction,double reach)const{
        auto hit=terrainRay(from,direction,reach);
        if(!hit||!landing(hit->point))return {};
        auto obstruction=hitBlock(from,direction,reach);
        if(obstruction&&obstruction->second<=hit->distance)return {};
        return hit;
    }
    static void appendStack(std::vector<TerrainVertex>& out,int x,int z,int count,double top){
        constexpr int faces[6][4]={{0,3,2,1},{4,5,6,7},{0,1,5,4},{3,7,6,2},{0,4,7,3},{1,2,6,5}};
        const double wx=x-TerrainRadius,wz=z-TerrainRadius;
        for(int k=0;k<count;++k){
            const Vec l{wx+.1,top+k*.65,wz+.1},h{wx+.9,l.y+.65,wz+.9};
            const std::array<Vec,8> v{{{l.x,l.y,l.z},{h.x,l.y,l.z},{h.x,l.y,h.z},{l.x,l.y,h.z},
                {l.x,h.y,l.z},{h.x,h.y,l.z},{h.x,h.y,h.z},{l.x,h.y,h.z}}};
            for(int f=0;f<6;++f){
                float shade=f==1?1.f:f<3?.7f:.85f;
                for(int j:{0,1,2,0,2,3}){auto p=v[faces[f][j]];out.push_back({float(p.x),float(p.y),float(p.z),.55f*shade,.35f*shade,.18f*shade});}
            }
        }
    }
    void appendStructures(std::vector<TerrainVertex>& out,int x0,int z0,int x1,int z1)const{
        for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x)if(const int count=blocks[z*GridSide+x])
            appendStack(out,x,z,count,roof(x,z).high());
    }
    void rebuildStructures(){
        structures.clear();appendStructures(structures,0,0,GridSide,GridSide);
        structuresDirty=false;
    }
    // Small value snapshot: no geometry, no XR state and no shared mutation.
    struct SaveSnapshot {
        std::array<int,GridStride*GridStride> edits;
        std::array<int,GridSide*GridSide> blocks;
        int resources;
        bool valid()const{
            long long balance=resources;
            if(resources<0)return false;
            for(int e:edits){if(e< -MaxEdit||e>MaxEdit)return false;balance+=e;}
            for(int b:blocks){if(b<0||b>MaxStack)return false;balance+=b*BlockCost;}
            return balance==0;
        }
        std::string encode()const{
            std::ostringstream s;s<<"SCALE_QUEST_WORLD_1 "<<resources<<'\n';
            for(int e:edits)s<<e<<' ';
            s<<'\n';
            for(int b:blocks)s<<b<<' ';
            s<<'\n';return s.str();
        }
        bool save(const std::filesystem::path& file)const{
#ifdef SCALE_LEVIATHAN_REFERENCE_NO_SAVE
            // Reference tank has no persistence. Fail closed, never touch disk.
            (void)file;return false;
#else
            if(!valid())return false;
            auto tmp=file;tmp+=".tmp";auto data=encode();
            FILE* f=std::fopen(tmp.c_str(),"wb");if(!f)return false;
            bool ok=std::fwrite(data.data(),1,data.size(),f)==data.size();
            ok=std::fflush(f)==0&&ok;ok=fsync(fileno(f))==0&&ok;ok=std::fclose(f)==0&&ok;
            if(ok)ok=std::rename(tmp.c_str(),file.c_str())==0;
            if(!ok){std::remove(tmp.c_str());return false;}return true;
#endif
        }
    };
    SaveSnapshot snapshot()const{return {edits,blocks,resources};}
    bool valid()const{return snapshot().valid();}
    std::string encode()const{return snapshot().encode();}
    bool decode(const std::string& data){
        if(data.size()>100000)return false;
        std::istringstream s(data);std::string magic;int inventory;
        std::array<int,GridStride*GridStride> e{};std::array<int,GridSide*GridSide> b{};
        if(!(s>>magic>>inventory)||magic!="SCALE_QUEST_WORLD_1"||inventory<0)return false;
        long long balance=inventory;
        for(auto& v:e){if(!(s>>v)||v< -MaxEdit||v>MaxEdit)return false;balance+=v;}
        for(auto& v:b){if(!(s>>v)||v<0||v>MaxStack)return false;balance+=v*BlockCost;}
        std::string extra;if(balance||(s>>extra))return false;
        for(int i=0;i<int(e.size());++i)if(e[i]&&(i%GridStride==0||i%GridStride==GridSide||i/GridStride==0||i/GridStride==GridSide))return false;
        for(int i=0;i<int(b.size());++i)if(b[i]){
            int x=i%GridSide,z=i/GridSide;
            if(x<1||z<1||x>=GridSide-1||z>=GridSide-1)return false;
            auto at=[&](int xx,int zz){int k=zz*GridStride+xx;return base[k]+e[k]*.25;};
            std::array<double,4> heights{at(x,z),at(x+1,z),at(x,z+1),at(x+1,z+1)};
            if(*std::max_element(heights.begin(),heights.end())-*std::min_element(heights.begin(),heights.end())>.5)return false;
        }
        edits=e;blocks=b;resources=inventory;++loadGeneration;
        // Invalidate old snapshots even if a reload restores identical bytes.
        // Existing resident structure buffers also need their new occupancy.
        dirtyCells.clear();dirtyBlocks.clear();
        for(int z=0;z<GridSide;++z)for(int x=0;x<GridSide;++x){
            refresh(x,z);dirtyBlocks.push_back(z*GridSide+x);
        }
        structuresDirty=true;saveDirty=false;return true;
    }
    bool load(const std::filesystem::path& file){
        std::error_code ec;auto size=std::filesystem::file_size(file,ec);
        if(ec||size>100000)return false;
        std::ifstream f(file,std::ios::binary);std::string data(static_cast<size_t>(size),'\0');
        return bool(f.read(data.data(),std::streamsize(size)))&&decode(data);
    }
    bool save(const std::filesystem::path& file){
        if(!snapshot().save(file))return false;
        saveDirty=false;return true;
    }
};
}
