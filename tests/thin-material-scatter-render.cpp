// Actual GL shader + original authored geometry. Each captured frame can be
// replayed by native DX12 WARP, independent of a player's save.
#include "../src/render-command-packet.hpp"
#include "../src/dx-replay.hpp"
#include "../src/arboreal-mesh.hpp"
#include "../src/ground-detail.hpp"
#include "../src/fractal-vault-art.hpp"
#include "../src/fractal-rootheart-art.hpp"
#include "../src/platform.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
namespace rp=renderpacket;
int main(int argc,char** argv){
 if(argc!=2)return 2;
 fs::path out=argv[1];fs::create_directories(out);
 if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
 SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
 auto* win=SDL_CreateWindow("Thin material native fixture",0,0,640,420,platform::OpenGL|platform::Hidden);
 if(!win)throw std::runtime_error(SDL_GetError());
 auto context=SDL_GL_CreateContext(win);
 if(!context)throw std::runtime_error(SDL_GetError());
 {
  rp::Recorder recorder;rp::RetainGeometry scope;Renderer r("assets");r.recordPackets(&recorder);
  Geometry tree,leaf,tip;
  arbor::mesh(tree,leaf,{{0,0,0},{12,13,12}},[](Cell p){
   if(p.y>=1&&p.y<7&&std::max(std::abs(p.x-6),std::abs(p.z-6))<=1)return int(Timber);
   return p.y>=5&&length(p.v()-Vec{6.,8.,6.})<4.1?int(Leaves):int(Air);
  },true,&tip,true);
  Geometry fern;grounddetail::fineFern(fern,{0,0,0},.73,.48,923u);
  Geometry amber;amber.box({-.018,-.030,-.006},{.018,.030,.001},Copper,{.92f,.72f,.45f});
  fractal::vaultart::markBoxFaces(amber,0);
  Geometry sap;const auto site=fractal::conform({fractal::Kind::Root,{},923u},[](double,double){return 0.;});
  if(!site)throw std::runtime_error("rootheart fixture");
  Vec sapCenter{},sapLight{};
  for(std::size_t i=0;i<site->count;++i){const auto& p=site->parts[i];if(fractal::rootheart::altarCap(*site,p)){
   fractal::rootheart::build(sap,p,true);sapCenter=(p.box.lo+p.box.hi)*.5;sapLight=fractal::rootheart::light(p);break;
  }}
  if(tree.points.empty()||leaf.points.empty()||fern.points.empty()||sap.points.empty())throw std::runtime_error("authored mesh missing");
  Mesh trunk,leaves,accents,fronds,plate,crystals;
  trunk.upload(tree);leaves.upload(leaf);accents.upload(tip);fronds.upload(fern);plate.upload(amber);crystals.upload(sap);
  trunk.terrainSurface=leaves.terrainSurface=accents.terrainSurface=fronds.terrainSurface=true;
  leaves.twoSidedLeaf=accents.twoSidedLeaf=fronds.twoSidedLeaf=true;
  const auto aim=[](View& v,Vec target){v.forward=unit(target-v.camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);};
  const auto capture=[&](const char* name,View v,const std::vector<Mesh*>& meshes,const std::array<Light,8>& lights={}){
   r.graphics().preset(3);r.graphics().resolution=100;r.graphics().aa=0;r.graphics().shadows=0;
   r.start(v,640,420,lights);r.faceCulling(false);for(auto* mesh:meshes)r.draw(*mesh);r.finishHud();r.settle();
   auto error=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));if(!error||error())throw std::runtime_error("GL draw error");
   r.screenshot(out/(std::string(name)+".ppm"));const auto* frame=r.lastRecordedFrame();
   if(!frame||!frame->complete||frame->missingGeometry)throw std::runtime_error("incomplete render packet");
   dxreplay::write(dxreplay::fromFrame(*frame),out/(std::string(name)+".dxreplay"));
  };
  View v;v.ambient=.64;v.sky={.12f,.18f,.22f};v.sunTint={1.f,.85f,.55f};v.dayCycle=true;
  v.fov=.68f;v.camera={-1,4,-5};aim(v,{6,7.5,6});v.sun=unit(Vec{.52,.15,.84});v.shadowSun=v.sun;
  capture("canopy",v,{&trunk,&leaves,&accents});
  v.fov=.90f;v.camera={0,.52,-1.05};aim(v,{0,.32,0});v.sun=unit(Vec{0,.18,.98});v.shadowSun=v.sun;
  std::array<Light,8> lamps{{{{.10,.65,.55},1.0f,true,{1.f,.67f,.30f}}}};
  capture("fern",v,{&fronds},lamps);
  v.fov=.75f;v.camera={0,0,.052};aim(v,{0,0,0});v.near=.00015;v.far=1;v.fog=1;v.ambient=.34;v.detailBody=.00146;
  v.fractalCracks[0]={.010,.027,-.009};v.fractalCrackRadius=.030;v.fractalCrackStrength=.95;
  capture("amber",v,{&plate});
  v.fov=.56f;v.camera=sapCenter+Vec{-.055,.052,.103};aim(v,sapCenter);v.detailBody=fractal::RevealSize;v.fractalCrackStrength=0;
  v.sapLights[0]=sapLight;v.sapLightCount=1;capture("sap",v,{&crystals});
 }
 SDL_GL_DeleteContext(context);SDL_DestroyWindow(win);SDL_Quit();std::cout<<"PASS four actual GL thin-material scenes and native replay packets\n";
}
