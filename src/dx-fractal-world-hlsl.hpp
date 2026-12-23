#pragma once

namespace dxfractal {
// Semantic-free SM5 pixel helper library for native recorded geometry replay.
// Not the OpenGL shader or a claim of backend parity. Positions and lengths
// are metres; relative = world - eye, with eye origin supplied separately
// so centimetre and submillimetre detail survive a distant world origin.
inline constexpr char WorldMaterialHlsl[]=R"HLSL(
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
Texture3D<float> geologyVolume : register(t2);
SamplerState geologySampler : register(s2);
#endif
static const float dxTau=6.28318530718;

float3 dxUnit(float3 v,float3 fallback) {
    float d=dot(v,v);
    return d>1.e-16?v*rsqrt(d):fallback;
}
float dxFootprint(float3 dx,float3 dy) {
    return max(length(dx),length(dy));
}
float dxWaveWindow(float2 k,float2 dx,float2 dy) {
    return 1.0-smoothstep(.43,2.14,max(abs(dot(k,dx)),abs(dot(k,dy))));
}

// Anchored cyclic value noise with analytic gradient. The lattice hash draws
// colours, not identities; its small period is far above the near-clip
// micrograin footprint. Blend to the mean as a band becomes unresolved.
float dxLattice(int3 cell) {
    uint3 bits=uint3(cell)&1023u;
    uint h=bits.x*0x8da6b343u ^ bits.y*0xd8163841u ^ bits.z*0xcb1ab31fu;
    h=(h^(h>>16u))*0x7feb352du;
    h=(h^(h>>15u))*0x846ca68bu;
    h=h^(h>>16u);
    return (float)(h&65535u)*(1.0/65535.0);
}
float4 dxNoise(float3 p) {
    int3 q=(int3)floor(p);
    float3 f=frac(p);
    float3 u=f*f*(3.0-2.0*f),du=6.0*f*(1.0-f);
    float a=dxLattice(q),b=dxLattice(q+int3(1,0,0));
    float c=dxLattice(q+int3(0,1,0)),d=dxLattice(q+int3(1,1,0));
    float e=dxLattice(q+int3(0,0,1)),g=dxLattice(q+int3(1,0,1));
    float h=dxLattice(q+int3(0,1,1)),i=dxLattice(q+int3(1,1,1));
    float lower=lerp(lerp(a,b,u.x),lerp(c,d,u.x),u.y);
    float upper=lerp(lerp(e,g,u.x),lerp(h,i,u.x),u.y);
    float gx=lerp(lerp(b-a,d-c,u.y),lerp(g-e,i-h,u.y),u.z)*du.x;
    float gy=lerp(lerp(c-a,d-b,u.x),lerp(h-e,i-g,u.x),u.z)*du.y;
    return float4(lerp(lower,upper,u.z)-.5,gx,gy,(upper-lower)*du.z);
}
float4 dxGrain(float3 rel,float3 eye,float3 dx,float3 dy,float3 k,float3 bias) {
    float coverage=dxFootprint(dx*k,dy*k);
    float keep=1.0-smoothstep(.45,1.55,coverage);
    if(keep<=0.)return float4(0,0,0,0);
    // Project the double-origin's float approximation down to the noise
    // period before multiplying our high-precision relative fragment data.
    float3 anchor=frac(eye*(k/1024.0))*1024.0;
    return dxNoise(anchor+rel*k+bias)*keep;
}
// Preserve sub-millimetre phase through camera rebasing. Integer cell
// multiplication happens exactly modulo the same 1024-cell lattice hash.
// Pixel-local derivatives never include the snapped eye anchor.
float4 dxGrainSplit(float3 rel,float3 whole,float3 fine,float3 dx,float3 dy,uint frequency,float3 bias) {
    float k=(float)frequency;
    float keep=1.0-smoothstep(.45,1.55,dxFootprint(dx,dy)*k);
    if(keep<=0.)return float4(0,0,0,0);
    uint3 anchor=((asuint((int3)whole)&1023u)*(frequency&1023u))&1023u;
    float3 local=rel*k+fine*k+bias;
    float3 period=frac(local*(1.0/1024.0))*1024.0;
    float3 cell=float3(anchor)+period;
    float4 grain=dxNoise(cell);
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
    // Same 64^3 world geology R8 samples as GL; integer cell phase
    // controls the texture coordinate while authored normals stay stable.
    grain.x=geologyVolume.SampleGrad(geologySampler,cell/64.0,dx*(k/64.0),dy*(k/64.0))-.5;
#endif
    return grain*keep;
}
void dxSeaShear(inout float2 p,inout float2 dx,inout float2 dy,
                inout float2 jx,inout float2 jy,float2 eye,float2 k,float t,float amp) {
    float keep=dxWaveWindow(k,dx,dy);
    float2 sideways=float2(-k.y,k.x)*(amp/length(k));
    float phase=dot(p,k)+fmod(dot(eye,k)+t,dxTau);
    float2 slope=sideways*(cos(phase)*keep);
    p+=sideways*(sin(phase)*keep);
    dx+=slope*dot(k,dx);dy+=slope*dot(k,dy);
    jx+=slope*dot(k,jx);jy+=slope*dot(k,jy);
}
float2 dxSeaBand(float2 p,float2 eye,float2 k,float time,float velocity,float amplitude,
                 float2 dx,float2 dy,inout float crest) {
    float keep=dxWaveWindow(k,dx,dy);
    float phase=dot(p,k)+fmod(dot(eye,k)-time*velocity,dxTau);
    crest+=sin(phase)*keep*amplitude;
    return (k/length(k))*(cos(phase)*keep*amplitude);
}
float3 dxReplayWater(float3 rel,float3 eye,float3 n,float2 uv,float3 dx,float3 dy,
                     float3 sun,float3 sky,float ambient,float elapsed,float quality) {
    float time=fmod(elapsed,1200.0)*(dxTau/1200.0);
    float2 p=rel.xz,ddxP=dx.xz,ddyP=dy.xz;
    float crest=0.;
    if(abs(n.y)>.65) {
        float2 slope=float2(0,0);
        if(quality>=3.0) {
            float2 jx=float2(1,0),jy=float2(0,1);
            dxSeaShear(p,ddxP,ddyP,jx,jy,eye.xz,float2(.36,.19),-time*71.,2.12);
            dxSeaShear(p,ddxP,ddyP,jx,jy,eye.xz,float2(-.31,.57),time*137.,1.36);
            dxSeaShear(p,ddxP,ddyP,jx,jy,eye.xz,float2(.79,-.49),-time*229.,.58);
            // Six asymmetric bearings with phi^0.60 wave-number spacing.
            slope+=dxSeaBand(p,eye.xz,float2(.9550,.3288),time,269.,.046,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(-.9899,.9151),time,-383.,.054,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(-.7464,-1.6372),time,487.,.050,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(2.3169,-.6322),time,-641.,.032,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(-.6656,3.1356),time,857.,.026,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(-3.0657,-2.9844),time,-1093.,.020,ddxP,ddyP,crest);
            slope=float2(dot(jx,slope),dot(jy,slope));
            slope/=1.0+2.25*dot(slope,slope);
        }else{
            slope+=dxSeaBand(p,eye.xz,float2(.67,.39),time,151.,.076,ddxP,ddyP,crest);
            slope+=dxSeaBand(p,eye.xz,float2(-1.37,1.75),time,397.,.042,ddxP,ddyP,crest);
        }
        n=dxUnit(float3(-slope.x,1.,-slope.y),n);
    }
    float3 v=dxUnit(-rel,float3(0,1,0));
    float facing=saturate(abs(dot(v,n)));
    float f=.0204+.9796*pow(1.0-facing,5.0);
    float3 reflection=lerp(sky,sky*float3(.44,.66,.86),smoothstep(0.,.7,abs(reflect(-v,n).y)));
    float3 body=lerp(float3(.009,.058,.087),float3(.034,.247,.29),saturate(ambient));
    // WaterTag is the live mesh's reserved UV.y range. No synthesized shore
    // proximity, nor refraction if the replay did not receive that metadata.
    bool bank=uv.y>=-128.001 && uv.y<=-127.0 && n.y>.65;
    if(bank){
        float shallow=saturate(uv.y+128.0);
        body=lerp(body,float3(.13,.23,.18)*(.23+.77*ambient),shallow*.61);
        float shimmer=saturate(.50+crest*2.4);
        body+=float3(.048,.070,.045)*pow(shimmer,4.0)*shallow*smoothstep(.03,.32,sun.y);
    }
    float3 halfV=dxUnit(sun+v,n);
    float highlight=pow(saturate(dot(n,halfV)),48.0)*smoothstep(.02,.30,sun.y);
    float3 color=lerp(body,reflection,f)+float3(.82,.72,.55)*highlight*.44;
    if(bank && uv.x>0.0){
        float foam=smoothstep(.67+.19*crest,.96,saturate(uv.x));
        foam*=1.0-smoothstep(.08,.33,dxFootprint(dx,dy));
        color=lerp(color,float3(.54,.68,.64)*(.28+.72*ambient),foam*(.28+.32*saturate(.5+crest*2.2)));
    }
    return color;
}
float3 dxFractalSky(float3 ray,float3 sunDirection,float3 sky,float ambient,float elapsed,float quality) {
    ray=dxUnit(ray,float3(0,1,0));
    float3 sun=dxUnit(sunDirection,float3(0,1,0));
    float sunMask=smoothstep(-.12,.22,sun.y);
    float twilight=smoothstep(-.15,.06,sun.y)*(1.0-smoothstep(.14,.48,sun.y));
    float horizon=exp(-max(0.,ray.y)*6.5);
    float forward=saturate(dot(ray,sun));
    float3 color=sky*lerp(.65,1.10,smoothstep(0.,.72,ray.y));
    color+=float3(.18,.076,.031)*twilight*horizon*(.31+.69*pow(forward,4.0));
    color+=float3(.37,.25,.12)*pow(forward,80.0)*sunMask;
    float2 projected=ray.xz*(.94/max(.10,ray.y));
    float3 projectedDx=float3(ddx(projected),0.0),projectedDy=float3(ddy(projected),0.0);
    if(quality>=2.0 && ray.y>.047){
        float age=fmod(elapsed,1200.0)*(dxTau/1200.0);
        float2 p=projected+float2(2.3*sin(age),1.8*cos(age)+.68*sin(age*2.0));
        float4 broad=dxGrain(float3(p,4.0),float3(0,0,0),projectedDx,projectedDy,float3(.8,.8,.8),float3(.72,.19,.47));
        float4 folds=dxGrain(float3(p,9.0),float3(0,0,0),projectedDx,projectedDy,float3(2.4,2.4,2.4),float3(.13,.93,.28));
        float cover=smoothstep(.020,.28,.72*broad.x+.28*folds.x)*smoothstep(.047,.19,ray.y);
        color=lerp(color,lerp(float3(.050,.065,.087),float3(.58,.62,.68),saturate(ambient)),cover*.52);
    }
    return color;
}
#if defined(DX_TERRAIN_MATERIAL)
bool dxTerrainUsesGeology(int layer);
void dxTerrainGeology(float3 relative,float3 whole,float3 fine,float3 dx,float3 dy,float3 n,
    float3 tint,int layer,float2 uv,float surfaceQuality,float invBody,out float3 albedo,out float3 normal,out float roughness);
#endif
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
float dxVaultGrain(float3 q,float3 dx,float3 dy,float frequency,float3 bias){
    float footprint=dxFootprint(dx,dy)*frequency*64.;
    return (geologyVolume.SampleGrad(geologySampler,frac(q*frequency+bias),dx*frequency,dy*frequency)-.5)*
        (1.-smoothstep(.5,1.55,footprint));
}
float3 dxVaultRelief(float3 dx,float3 dy,float3 normal,float height,float strength,float invBody){
    dx*=invBody;dy*=invBody;
    float3 a=cross(dy,normal),b=cross(normal,dx);
    float det=dot(dx,a);
    float3 gradient=sign(det)*(ddx(height)*a+ddy(height)*b);
    float fade=1.-smoothstep(.028,.22,dxFootprint(dx,dy));
    float3 slope=strength*fade*gradient/max(abs(det),1.e-12);
    slope*=min(1.,.65/max(length(slope),1.e-6));
    return abs(det)<1.e-12?normal:dxUnit(normal-slope*.75,normal);
}
void dxWeatheredHost(float3 relative,float3 originFine,float3 dx,float3 dy,float3 tint,
    float2 uv,float3 sun,float ambient,float invBody,inout float3 n,out float3 base){
    float height=saturate(-96.-uv.y);
    float3 p=relative+originFine;
    float pixelWorld=dxFootprint(dx,dy);
    float3 q=p*2.+float3(.32,.71,.09);
    float stoneCloud=geologyVolume.SampleGrad(geologySampler,frac(q),dx*2.,dy*2.);
    float grit=geologyVolume.SampleGrad(geologySampler,frac(q*6.+float3(.57,.18,.48)),dx*12.,dy*12.)-.5;
    grit*=1.-smoothstep(.45,1.6,pixelWorld*768.);
    // Fractures are world anchored, with integer periodic normals so the
    // existing modulo-metre phase remains continuous. The main normal has
    // a 27-degree tilt (sqrt(6^2+3^2)/13); conjugate faces cut the beds.
    float3 stripe=float3(6.,13.,-3.)*dxTau;
    float3 jointA=float3(11.,1.,7.)*dxTau,jointB=float3(-7.,2.,13.)*dxTau;
    float strata=sin(dot(p,stripe)+3.4*stoneCloud+1.2*grit);
    float joint0=sin(dot(p,jointA)+3.7*stoneCloud),joint1=sin(dot(p,jointB)-2.8*stoneCloud);
    float aaJ0=max(.045,max(abs(dot(dx,jointA)),abs(dot(dy,jointA))));
    float aaJ1=max(.045,max(abs(dot(dx,jointB)),abs(dot(dy,jointB))));
    float crack0=(1.-smoothstep(.045,.080+aaJ0,abs(joint0)))*(1.-smoothstep(.35,1.8,aaJ0));
    float crack1=(1.-smoothstep(.040,.070+aaJ1,abs(joint1)))*(1.-smoothstep(.35,1.8,aaJ1));
    float fractures=max(crack0*.65,crack1*.74)*smoothstep(.26,.63,stoneCloud+grit*.13);
    float blockTone=.54+.28*smoothstep(-.32,.32,joint0)+.18*smoothstep(-.28,.28,joint1);
)HLSL"
    R"HLSL(    float band=(smoothstep(.22,.84,strata)-.5)*(1.-smoothstep(.58,2.7,max(abs(dot(dx,stripe)),abs(dot(dy,stripe)))));
    // The rock breaks into overlapping tilted mineral domains, not complete rings.
    float interruption=smoothstep(.24,.64,stoneCloud+.16*joint0-.10*joint1);
    band*=.28+.72*interruption;
    float3 granite=lerp(float3(.27,.28,.27),float3(.55,.55,.50),stoneCloud);
    granite*=.82+.32*blockTone+band*.20+grit*.24-fractures*.25;
    float3 geometric=dxUnit(cross(dx,dy),n);
    if(dot(geometric,n)<0.)geometric=-geometric;
    float shelter=1.-smoothstep(.38,.93,geometric.y);
    float moss=(1.-smoothstep(.10,.52,height))*smoothstep(.28,.70,stoneCloud+grit*.30+.11*joint1)*(.55+.45*shelter);
    base=lerp(granite*tint,float3(.18,.25,.105)*(.65+.62*stoneCloud),moss*.87);
    float seamLine=height-.55+(stoneCloud-.5)*.23;
    float aa=max(.002,fwidth(seamLine));
    float cut=(1.-smoothstep(.007,.013+aa,abs(seamLine)))*smoothstep(.35,.59,stoneCloud)*smoothstep(-.16,.65,joint0)*
        (1.-smoothstep(.012,.041,aa));
    float3 N=dxUnit(lerp(n,geometric,.51),n);
    float3 H=dxUnit(sun+dxUnit(-relative,n)+float3(1.e-6,1.e-6,1.e-6),n);
    float glint=pow(max(0.,dot(N,H)),36.)*max(0.,dot(N,sun))*ambient;
    base*=1.-cut*.29;
    base+=float3(.19,.17,.12)*cut*glint;
    n=dxVaultRelief(dx,dy,N,stoneCloud*.43+band*.21+blockTone*.18+grit*.12-fractures*.15,.010,invBody);
}
void dxVaultSurface(float3 relative,float3 originFine,float3 dx,float3 dy,float3 tint,
    int layer,float tag,float2 uv,float ambient,float invBody,inout float3 n,out float3 base){
    bool stone=layer==3,wood=layer==8,brine=layer==13,amber=layer==18,marker=layer==28;
    float3 axis=wood?float3(3,1,3):marker?float3(2,1,2):float3(1,1,1);
    float3 q=(relative+originFine)*axis;
    float3 x=dx*axis,y=dy*axis;
    float broad=dxVaultGrain(q,x,y,1.,float3(.54,.33,.81));
    float body=dxVaultGrain(q,x,y,3.,float3(.17,.64,.28));
    float fine=dxVaultGrain(q,x,y,11.,float3(.37,.21,.53));
    float minute=dxVaultGrain(q,x,y,89.,float3(.21,.03,.77));
    float dust=dxVaultGrain(q,x,y,353.,float3(.67,.33,.15));
    float relief=broad*.43+body*.27+fine*.15+minute*.10+dust*.05;
    float strength=.0052;
    base=tint;
    if(stone){
)HLSL"
    R"HLSL(        base*=float3(.64,.66,.67)*(1.+broad*.36+body*.24+fine*.14);
        base+=float3(.080,.066,.042)*smoothstep(.13,.29,body+fine*.44);
    }else if(brine){
        base*=lerp(float3(.31,.49,.48),float3(.60,.85,.75),smoothstep(.03,.24,broad+.68*body))*(1.+fine*.13);
        strength=.0025;
    }else if(amber){
        base*=float3(.81,.59,.31)*(1.+.40*broad+.22*body+.10*fine);strength=.0028;
    }else if(marker){
        base*=float3(.55,.67,.76)*(1.+.26*broad+.18*body);
        base+=float3(.073,.081,.071)*smoothstep(.12,.28,body+fine*.35);
    }else if(wood){
        base*=float3(.61,.52,.40)*(1.+.54*broad+.35*body+.16*fine);
    }else{
        base*=.83+.29*broad+.18*body+.09*fine;strength=.003;
    }
    base*=1.+minute*.28+dust*.15;
    if(stone||brine||marker)base+=float3(.055,.063,.060)*smoothstep(.09,.22,minute+dust*.55);
    float grazing=1.-saturate(abs(dot(n,dxUnit(-relative,n))));
    float edge=grazing*grazing*grazing;
    base+=edge*(brine?float3(.10,.17,.14):amber?float3(.16,.075,.022):
        marker?float3(.036,.055,.067):float3(.021,.024,.026))*(.48+.52*ambient);
    n=dxVaultRelief(dx,dy,n,relief,strength,invBody);
    if(tag>.236){
        float2 box=saturate(uv),edgeUV=min(box,1.-box);
        float d=min(edgeUV.x,edgeUV.y);
        float footprint=max(length(ddx(box)),length(ddy(box)));
        float aa=min(footprint,.035);
        float ao=1.-smoothstep(.004-aa,.045+aa,d);
        float ridge=smoothstep(.006-aa,.020+aa,d)*(1.-smoothstep(.023-aa,.052+aa,d));
        base*=1.-.16*ao+.10*ridge;
        float faceMetres=clamp(dxFootprint(dx,dy)/max(footprint,1.e-7),1.e-5,.5);
        n=dxVaultRelief(dx,dy,n,smoothstep(0.,.050,d),faceMetres*.018,invBody);
    }
}
#endif
float3 dxFractalWorldSurface(float3 relative,float3 worldOrigin,float3 worldOriginWhole,float3 worldOriginFine,float3 geomNormal,float3 tint,
                        float rawMaterial,float2 uv,float elapsed,float3 sunDirection,
                        float3 sky,float ambient,float fogDistance,float quality,bool sampledArray,bool terrainSurface,float invBody,
                        out float3 materialReflectance,out float3 materialNormal,out float materialRoughness) {
    // Derivatives belong to screen-space position, not the divergent
    // material branches below. Keep them based on camera-relative metres.
    float3 dx=ddx(relative),dy=ddy(relative);
    int layer=(int)rawMaterial;
    float tag=frac(rawMaterial);
    float3 sun=dxUnit(sunDirection,float3(0,1,0));
    float3 n=dxUnit(geomNormal,float3(0,1,0));
    float3 viewDir=dxUnit(-relative,float3(0,1,0));
    float fog=smoothstep(fogDistance*.49,max(fogDistance,.02),length(relative));
    // FXC's SM5 definite-assignment pass must see one initialized colour
    // at the common exit; derivatives and fog are shared by both paths.
    float3 color=sky;
    materialReflectance=max(tint,0.);materialNormal=n;materialRoughness=.74;
    if(layer==14){
        color=dxReplayWater(relative,worldOrigin,n,uv,dx,dy,sun,sky,ambient,elapsed,quality);
    }else{
        bool vault=tag>.229 && tag<.240;
        bool host=layer==3 && tag>.210 && tag<.226 && uv.y<=-96. && uv.y>=-97.;
        bool amber=(layer==18 && vault) || (layer==13 && abs(tag-.2275390625)<.0001);
        bool wood=layer==8 || layer==40 || layer==41 || layer==43 || layer==45 || layer==46;
        bool mineral=layer==3 || layer==13 || layer==15 || host;
        bool soil=(layer>=1 && layer<=2) || layer==12;
        float3 base=tint;
        if(!sampledArray){
        if(wood)base*=float3(.65,.48,.32);
        else if(amber)base*=float3(1.10,.52,.14);
        else if(mineral)base*=float3(.58,.59,.56);
        else if(soil)base*=layer==1?float3(.40,.54,.28):float3(.59,.46,.31);
        else if(layer==9)base*=float3(.46,.66,.32);
        else if(layer==4)base*=float3(.62,.37,.24);
        else if(layer==5 || layer==19)base*=float3(.57,.54,.48);
        else if(layer==6)base*=float3(.28,.32,.35);
        else if(layer==7)base*=float3(.41,.47,.55);
        else if(layer==10)base*=float3(.66,.43,.32);
        else if(layer==28 && vault)base*=float3(.45,.53,.62);
        if(layer==13 && vault && !amber)base*=float3(.68,.94,.92);
        if(host)base*=float3(.88,.91,.94);
        }

        float roughness=.74;
        bool terrainMaterial=false;
#if defined(DX_TERRAIN_MATERIAL)
        terrainMaterial=terrainSurface&&!host&&!vault&&dxTerrainUsesGeology(layer);
        if(terrainMaterial){
            float3 physicalBase,physicalNormal;float physicalRoughness;
            dxTerrainGeology(relative,worldOriginWhole,worldOriginFine,dx,dy,n,tint,layer,uv,quality,invBody,
                physicalBase,physicalNormal,physicalRoughness);
            base=physicalBase;n=physicalNormal;roughness=physicalRoughness;
        }
#endif
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
        // The exact authored GL volume, axis, biases, five bands and
        // screen-space relief are available only with the real native SRV.
        if(host&&terrainSurface&&quality>=3.0){
            dxWeatheredHost(relative,worldOriginFine,dx,dy,tint,uv,sun,ambient,invBody,n,base);
            terrainMaterial=true;
        }else if(vault&&!terrainSurface&&quality>=3.0){
            dxVaultSurface(relative,worldOriginFine,dx,dy,tint,layer,tag,uv,ambient,invBody,n,base);
            terrainMaterial=true;
        }
#endif
        if(!terrainMaterial&&quality>=2.0 && (wood||mineral||amber||soil||vault)){
            // Wood stretches along Y; root shoulders reorient onto the
            // horizontal flare without abrupt UV islands.
            float shoulder=smoothstep(.24,.85,abs(n.y));
            float3 rootScale=lerp(float3(24,2.1,24),abs(n.x)>abs(n.z)?float3(6,18,28):float3(28,18,6),shoulder);
            float3 axis=wood?rootScale:float3(4,4,4);
            float tierFrequency=vault?14.0:1.0;
            float4 coarse=dxGrain(relative,worldOrigin,dx,dy,axis*tierFrequency,float3(.61,.24,.83));
            float4 stone=dxGrain(relative,worldOrigin,dx,dy,axis*(4.0*tierFrequency),float3(.18,.57,.34));
            float4 fine=dxGrain(relative,worldOrigin,dx,dy,axis*(17.0*tierFrequency),float3(.82,.31,.11));
            float4 micro=float4(0.,0.,0.,0.),dust=float4(0.,0.,0.,0.);
            if(vault||host){
                coarse=dxGrainSplit(relative,worldOriginWhole,worldOriginFine,dx,dy,64u,float3(.61,.24,.83));
                stone=dxGrainSplit(relative,worldOriginWhole,worldOriginFine,dx,dy,192u,float3(.18,.57,.34));
                fine=dxGrainSplit(relative,worldOriginWhole,worldOriginFine,dx,dy,704u,float3(.82,.31,.11));
                if(quality>=3.0){
                    micro=dxGrainSplit(relative,worldOriginWhole,worldOriginFine,dx,dy,5696u,float3(.42,.18,.78));
                    // 1/22592m = 44.26 micrometres; exact modular phase,
                    // continuously filtered to zero above the footprint.
                    dust=dxGrainSplit(relative,worldOriginWhole,worldOriginFine,dx,dy,22592u,float3(.23,.67,.19));
                }
            }
            float grain=.39*coarse.x+.27*stone.x+.21*fine.x+.09*micro.x+.04*dust.x;
            if(wood){
                float grooves=smoothstep(-.30,.23,coarse.x+.24*stone.x)-.5;
                base*=1.0+.67*grooves+.32*fine.x;
            }else if(amber){
                base=lerp(base*.65,base*1.35,saturate(.55+.65*coarse.x+.48*fine.x));
            }else{
                base*=1.0+.64*grain;
                if(mineral)base+=float3(.08,.078,.064)*smoothstep(.08,.30,stone.x)*smoothstep(.055,.23,coarse.x);
            }
            float3 gradient=.09*coarse.yzw+.054*stone.yzw+.028*fine.yzw+.0075*micro.yzw+.002*dust.yzw;
            n=dxUnit(n-(gradient-n*dot(n,gradient)),n);
            roughness=saturate((amber?.35:wood?.66:.77)+.29*grain);
        }
        materialReflectance=max(base,0.);materialNormal=n;materialRoughness=roughness;
        float direct=saturate(dot(n,sun))*smoothstep(-.02,.20,sun.y);
        float3 bounce=lerp(float3(.70,.61,.54),float3(.83,.90,.98),.5+.5*n.y);
        float grazing=1.0-saturate(abs(dot(viewDir,n)));
        float sheen=pow(saturate(dot(n,dxUnit(viewDir+sun,n))),lerp(84.0,11.0,roughness))*direct;
        color=max(base,float3(0,0,0))*((.19+.58*ambient)*bounce+.53*direct);
        color+=sheen*(amber?float3(.26,.112,.026):float3(.074,.080,.083))*(.23+.77*grazing);
    }
    return lerp(color,sky,fog);
}
float3 dxFractalWorldAnchored(float3 relative,float3 worldOrigin,float3 worldOriginWhole,float3 worldOriginFine,float3 geomNormal,float3 tint,
                        float rawMaterial,float2 uv,float elapsed,float3 sunDirection,
                        float3 sky,float ambient,float fogDistance,float quality,bool sampledArray=false,bool terrainSurface=false,float invBody=1.) {
    float3 base,normal;float roughness;
    return dxFractalWorldSurface(relative,worldOrigin,worldOriginWhole,worldOriginFine,geomNormal,tint,
        rawMaterial,uv,elapsed,sunDirection,sky,ambient,fogDistance,quality,sampledArray,terrainSurface,invBody,
        base,normal,roughness);
}
float3 dxFractalWorldSplit(float3 relative,float3 worldOriginWhole,float3 worldOriginFine,float3 geomNormal,float3 tint,
                          float rawMaterial,float2 uv,float elapsed,float3 sunDirection,float3 sky,
                          float ambient,float fogDistance,float quality) {
    return dxFractalWorldAnchored(relative,worldOriginWhole+worldOriginFine,worldOriginWhole,worldOriginFine,
        geomNormal,tint,rawMaterial,uv,elapsed,sunDirection,sky,ambient,fogDistance,quality,false);
}
float3 dxFractalWorldAt(float3 relative,float3 worldOrigin,float3 geomNormal,float3 tint,
                        float rawMaterial,float2 uv,float elapsed,float3 sunDirection,
                        float3 sky,float ambient,float fogDistance,float quality) {
    float3 whole=floor(worldOrigin);
    return dxFractalWorldSplit(relative,whole,worldOrigin-whole,geomNormal,tint,rawMaterial,uv,
                               elapsed,sunDirection,sky,ambient,fogDistance,quality);
}
float3 dxFractalWorld(float3 relative,float3 world,float3 geomNormal,float3 tint,
                      float rawMaterial,float elapsed,float3 sunDirection,float3 sky,
                      float ambient,float fogDistance,float quality) {
    return dxFractalWorldAt(relative,world-relative,geomNormal,tint,rawMaterial,float2(0,0),
                            elapsed,sunDirection,sky,ambient,fogDistance,quality);
}
)HLSL";
}
