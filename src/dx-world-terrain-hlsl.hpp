#pragma once

namespace dxfractal {
// SM5 fragment helpers. Uses the existing authored 64^3 R8 geology
// binding (t2/s2), not a second texture or heuristic palette.
inline constexpr char TerrainMaterialHlsl[]=R"HLSL(
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
struct DxTerrainContext {
    float3 relative,whole,fine,dx,dy;
};

// Periodicity belongs to the texture, not the mesh or the camera. Reducing
// signed integral metres first bounds math and keeps decimal GL frequencies
// exact through camera rebases, including negative coordinates. Use
// explicit local gradients so the wrapped phase never affects mip choice.
float3 dxTerrainAnchor(float3 whole,int3 numerator,int denominator) {
    // CPU phase is a nonnegative integer residue, frequencies are positive.
    // Unsigned radix arithmetic avoids the native FXC signed div/mod warning.
    uint divisor=(uint)denominator;uint3 n=(uint3)numerator;
    uint3 bounded=(uint3)whole % divisor;
    uint3 coarse=(bounded/256u)*n % divisor;
    return float3((coarse*256u+(bounded%256u)*n) % divisor)/float(divisor);
}
float dxTerrainSample(DxTerrainContext ctx,int3 numerator,int denominator,float3 bias) {
    float3 frequency=float3(numerator)/float(denominator);
    float3 local=(ctx.relative+ctx.fine)*frequency+bias;
    return geologyVolume.SampleGrad(geologySampler,
        dxTerrainAnchor(ctx.whole,numerator,denominator)+frac(local),
        ctx.dx*frequency+ddx(bias),ctx.dy*frequency+ddy(bias));
}
bool dxTerrainUsesGeology(int layer) {
    return (layer>=1 && layer<=13 && layer!=11)||layer==15||layer==42;
}
float3 dxTerrainPigment(DxTerrainContext ctx,float3 normal,int layer,float2 uv,float surfaceQuality,out float relief){
    relief=.5;float3 output=float3(0,0,0);
    if(layer==8){
        // These are continuous absolute-world fields, not face UV tiles.
        // The bole stretches its fibers vertically. On rising root shoulders,
        // extend the same bands outward along the grain instead of exposing a
        // round transverse noise cross section. Slope only blends fields; it
        // never selects between two coordinate systems at a voxel boundary.
        float bend=dxTerrainSample(ctx,int3(200,33,200),6400,float3(.23,.17,.62))-.5;
        float3 w=float3(bend,0.,-bend)*.004;
        float grain=dxTerrainSample(ctx,int3(1000,32,1000),6400,w*float3(10.,.32,10.));
        float fine=surfaceQuality>=2?dxTerrainSample(ctx,int3(42000,1344,42000),64000,w*float3(42.,1.344,42.)+float3(.29,.21,.68)):grain;
        float shoulder=smoothstep(.24,.83,normal.y);
        if(shoulder>0.){
            float2 radial=normal.xz*normal.xz+float2(.04,.04);
            float acrossX=radial.y/(radial.x+radial.y);
            float x=dxTerrainSample(ctx,int3(150,61,1300),6400,w*float3(1.5,.61,13.)+float3(.18,.54,.11));
            float z=dxTerrainSample(ctx,int3(1300,61,150),6400,w*float3(13.,.61,1.5)+float3(.18,.54,.11));
            float root=lerp(x,z,acrossX);
            grain=lerp(grain,root,shoulder*.93);
            float rootFibers=root;
            if(surfaceQuality>=2){
                // Keep the fine octave elongated on the flare too, rather
                // than washing it out with the broad root octave.
                float xf=dxTerrainSample(ctx,int3(500,150,4400),6400,w*float3(5.,1.5,44.)+float3(.69,.12,.39));
                float zf=dxTerrainSample(ctx,int3(4400,150,500),6400,w*float3(44.,1.5,5.)+float3(.69,.12,.39));
                rootFibers=lerp(xf,zf,acrossX);
            }
            fine=lerp(fine,rootFibers,shoulder*.88);
        }
        float split=grain+.15*(fine-.5);
        float plate=smoothstep(.27,.72,split);
        float crease=1.-smoothstep(.22,.37,split);
        float edge=smoothstep(.38,.48,split)*(1.-smoothstep(.48,.62,split));
        float resolved=1.-smoothstep(.065,.24,fwidth(split));
        float3 bark=lerp(float3(.235,.154,.109),float3(.434,.310,.220),plate);
        float fiberContrast=(fine-.5)*(1.-smoothstep(.08,.29,fwidth(fine)))*(surfaceQuality>=2?1.35:1.);
        bark+=fiberContrast*float3(.142,.104,.073);
        bark*=1.-crease*resolved*(surfaceQuality>=2?.42:.18);
        bark+=edge*resolved*float3(.029,.019,.013);
        relief=.64*plate+.23*fiberContrast+.13*edge*resolved;
        if(surfaceQuality>=2)relief+=resolved*(.17*edge-.26*crease);
        // No low-frequency green paste on the root flare. Moss, where wanted,
        // belongs to discrete growth/ground-cover art, not a slope color mask.
        output=bark*(1.+bend*.07);
    }else{
    float drift=dxTerrainSample(ctx,int3(180,180,180),6400,0.0);
    if(layer==9){
        // Deep forest greens, fresh tips, small clusters and fine veins.
        float mass=dxTerrainSample(ctx,int3(76,110,76),6400,0.0);
        float sprays=dxTerrainSample(ctx,int3(480,650,480),6400,float3(.1,.48,.23));
        float blades=dxTerrainSample(ctx,int3(1750,2200,1750),6400,0.0);
        float veins=surfaceQuality>=2?dxTerrainSample(ctx,int3(5200,6100,5200),6400,0.0):blades;
        float value=.25*mass+.50*sprays+.25*blades;
        float3 deep=float3(.035,.105,.032),middle=float3(.13,.28,.060),tip=float3(.32,.47,.15);
        float3 pigment=lerp(deep,middle,smoothstep(.19,.55,value));
        pigment=lerp(pigment,tip,smoothstep(.52,.83,value));
        pigment*=.74+.28*veins+.06*max(0.0,normal.y);
        relief=.20*sprays+.55*blades+.25*veins;
        output=pigment;
    }else{
    float3 folded=float3(0.18,0.32,-0.13)*(drift-0.5);
    float body=dxTerrainSample(ctx,int3(500,500,500),6400,folded*(5.0/64.0));
    float fleck=dxTerrainSample(ctx,surfaceQuality==2.?int3(9600,9600,9600):int3(2400,2400,2400),6400,folded*((surfaceQuality==2.?96.:24.)/64.0));
    float sand=surfaceQuality>=3?dxTerrainSample(ctx,int3(9200,9200,9200),6400,0.0):fleck;
    relief=.20*body+.48*fleck+.32*sand;
    // Geological veins follow warped *three-dimensional* strata. The prior
    // cosine of x/y/z painted broad concentric rings on horizontal dirt.
    float bed=0.0;
    float3 stone=0.0;
    if(layer==3 || layer==4 || layer==5 || layer==6 || layer==7 || layer==13 || layer==15){
        float strata=dxTerrainSample(ctx,int3(448,3328,448),6400,folded*float3(.07,.52,.07)+float3(body*4.,drift*1.9,body*3.));
        bed=smoothstep(0.63,0.77,strata);
        float seam=(1.0-smoothstep(0.34,0.72,abs(body-fleck)))*(0.18+0.43*bed);
        stone=lerp(float3(0.30,0.32,0.33),float3(0.55,0.55,0.51),0.58*body+0.42*drift);
        stone+=float3(0.043,0.039,0.032)*seam;
    }
    float3 pigment=stone;
    if(layer==4 || layer==5 || layer==6 || layer==7 || layer==13){
        float lens=dxTerrainSample(ctx,int3(300,700,350),6400,float3(2.3,5.1,1.7)*(drift/64.0));
        float ore=smoothstep(0.35,0.71,0.58*lens+0.23*body+0.12*fleck+0.07*bed);
        float3 mineral=layer==4?float3(0.65,0.39,0.19):layer==5?float3(0.64,0.31,0.15):
            layer==6?float3(0.12,0.14,0.15):layer==7?float3(0.24,0.26,0.33):float3(0.83,0.80,0.74);
        pigment=lerp(stone,mineral,ore);
    }else if(layer==1 || layer==42){
        float3 soil=lerp(float3(0.29,0.19,0.125),float3(0.49,0.34,0.21),body);
        // Cooler hillside greens and small mottled patches, using the existing
        // noise samples rather than extra texture lookups or a new atlas.
        float meadow=smoothstep(.25,.78,drift);
        float3 turf=lerp(float3(.105,.19,.055),float3(.36,.43,.16),.65*body+.35*drift);
        turf=lerp(turf,turf*float3(.94,1.07,.91),meadow*.65);
        turf*=.77+.26*fleck+.15*sand;
        if(surfaceQuality>=2)turf*=.88+.20*smoothstep(.28,.74,sand);
        // Grass retreats from nearly vertical banks and exposed cut faces.
        float green=smoothstep(0.26,0.83,normal.y+0.07*(fleck-0.5));
        pigment=lerp(soil,turf,green);
        if(layer==42){
            // Irregular worn earth with small gravel and grass intrusions.
            // uv.x is the continuous signed path edge sampled on the roof.
            float irregular=dxTerrainSample(ctx,int3(1344,704,1344),6400,float3(.27,.61,.42));
            float edge=uv.x+(irregular-.5)*.55;
            float worn=smoothstep(-.50,.42,edge);
            float grit=dxTerrainSample(ctx,int3(7040,1920,7040),6400,0.0);
            float gravel=smoothstep(.64,.85,grit)*smoothstep(.38,.70,fleck);
            float3 earth=lerp(float3(.29,.225,.155),float3(.48,.385,.26),.62*body+.38*fleck);
            earth=lerp(earth,float3(.59,.54,.43),gravel*.60);
            earth*=.87+.24*grit;
            pigment=lerp(pigment,earth,worn);
            relief=lerp(relief,.45*grit+.35*fleck+.20*sand,worn);
        }
    }else if(layer==2){
        float grain=dxTerrainSample(ctx,int3(1100,310,1080),6400,(body*2.7)/64.0);
        pigment=lerp(float3(0.31,0.21,0.145),float3(0.51,0.37,0.25),0.55*body+0.45*grain);
    }
    else if(layer==10)pigment=lerp(float3(0.45,0.28,0.22),float3(0.64,0.43,0.32),body);
    else if(layer==12)pigment=lerp(float3(0.63,0.53,0.36),float3(0.82,0.74,0.54),body);
    else if(layer==15)pigment=stone*0.64;
    if(surfaceQuality>=2 && (layer==1||layer==2||layer==42||layer==3||layer==4||layer==5||layer==6||layer==7||layer==13||layer==15)){
        float resolved=(1.-smoothstep(.045,.19,fwidth(sand)))*
                       (1.-smoothstep(.018,.075,max(length(ctx.dx),length(ctx.dy))));
        float grains=(sand-.5)*resolved;
        pigment*=1.+grains*(surfaceQuality==2.?.43:.26);
        relief+=grains*(surfaceQuality==2.?.42:.24);
    }
    output=pigment*(0.82+0.22*fleck+0.17*sand);
    }
    }
    return output;
}


)HLSL"
    R"HLSL(// Only use this for captured terrain draw spans. Ordinary authored atlas
// meshes (and the separately tagged Ultra coastal host) have other inputs.
void dxTerrainGeology(float3 relative,float3 whole,float3 fine,float3 dx,float3 dy,
                       float3 n,float3 tint,int layer,float2 uv,float surfaceQuality,
                       float invBody,out float3 albedo,out float3 normal,out float roughness) {
    DxTerrainContext ctx;
    ctx.relative=relative;ctx.whole=whole;ctx.fine=fine;ctx.dx=dx;ctx.dy=dy;
    float height;
    albedo=dxTerrainPigment(ctx,n,layer,uv,surfaceQuality,height);
    if(layer==9)albedo*=tint; // authored foliage colours, as in GL
    normal=n;
    // Store the exact GL cuticle/soil roughness basis plus the extra
    // ground-detail bias; the specular shader uses the same relief sample.
    roughness=0.;
    if(surfaceQuality>=3.0 && layer!=8 && invBody<64.0){
        float footprint=max(length(dx),length(dy))*invBody;
        float fade=(1.-smoothstep(.025,.12,footprint))*(1.-smoothstep(4.,64.,invBody));
        float grit=dxTerrainSample(ctx,int3(16000,16000,16000),6400,float3(.19,.37,.67));
        albedo*=1.+(grit-.5)*.34*fade;
        height=lerp(height,grit,.22*fade);
    }

    if(surfaceQuality>=2.0 && (layer==1 || layer==2 || layer==42 ||
       layer==3 || layer==4 || layer==5 || layer==6 || layer==7 || layer==13 || layer==15)){
        float distanceFade=1.-smoothstep(surfaceQuality==2.?3.5:7.,surfaceQuality==2.?10.:22.,length(relative));
        float scaleFade=1.-smoothstep(4.,16.,invBody);
        float mask=distanceFade*scaleFade*(surfaceQuality==2.?.58:1.);
        if(mask>0.){
            bool mineral=layer==3||layer==4||layer==5||layer==6||layer==7||layer==13||layer==15;
            float wear=layer==42?smoothstep(-.43,.35,uv.x):0.;
            float turf=(layer==1||layer==42)?(1.-wear)*smoothstep(.40,.81,n.y):0.;
            float3 axis=mineral?float3(3.25,2.2,3.65):float3(2.0,2.5,2.26);
            float vis=1.-smoothstep(.011,.043,max(length(dx*axis),length(dy*axis)));
            // Axes in exact units of 1/10000 cycles per metre.
            float g0=dxTerrainSample(ctx,mineral?int3(13975,9460,15695):int3(8600,10750,9718),10000,float3(.24,.72,.39));
            float g1=dxTerrainSample(ctx,mineral?int3(32500,22000,36500):int3(20000,25000,22600),10000,float3(.63,.19,.48));
            float g2=dxTerrainSample(ctx,mineral?int3(68900,46640,77380):int3(42400,53000,47912),10000,float3(.15,.47,.86));
            float4 g=float4(g0,g1,g2,vis);
            float reliefFade=mask*g.w;
            float grit=smoothstep(.58,.80,g.y)*smoothstep(.34,.68,g.x);
            float micro=(g.z-.5)*(1.-smoothstep(.04,.27,fwidth(g.z)));
            float dust=(g.x-.5)*.17+(g.y-.5)*.20;
            albedo*=1.+mask*dust;
            if(mineral){
                float crystal=smoothstep(.66,.87,g.z)*smoothstep(.48,.67,g.x);
                albedo*=1.+reliefFade*(micro*.24+grit*.26-.11);
                albedo+=float3(.19,.19,.17)*crystal*reliefFade*.68;
                height+=reliefFade*(.43*(grit-.42)+.29*micro);
                roughness+=reliefFade*(.08-.21*crystal);
            }else{
                // Flatten worn dirt without leveling the actual roof.
                // Foot traffic compacts the shoulders of wheel tracks.
                float flecks=grit*smoothstep(.34,.63,g.z);
)HLSL"
    R"HLSL(                float rut=layer==42?(.38+.55*g.x)*(1.-smoothstep(.12,.44,abs(uv.x-.79+(g.x-.5)*.32))):0.;
                float wet=layer==42?smoothstep(.47,.69,g.x)*
                    (1.-smoothstep(.18,.67,abs(uv.x+.04))):0.;
                float earth=(1.-turf)*reliefFade;
                float3 chipTint=lerp(float3(.41,.34,.27),float3(.64,.58,.47),g.x);
                albedo=lerp(albedo,chipTint,flecks*earth*.47);
                albedo*=1.-mask*(.14*rut+.24*wet)*(1.-turf*.38);
                float clover=smoothstep(.57,.77,g.x)*smoothstep(.40,.66,g.y);
                float velvet=smoothstep(.29,.70,g.z);
                albedo=lerp(albedo,albedo*float3(.79,1.16,.69)+float3(.009,.016,.003),
                    turf*reliefFade*clover*.70);
                height+=earth*(.52*(flecks-.10)+.19*micro-.14*rut-.10*wet)
                    +turf*reliefFade*(.30*clover+.21*velvet-.22);
                roughness+=mask*(.08*flecks-.22*wet-.06*rut+.08*turf*clover);
            }
        }
    }
    const bool vegetation=layer==1||layer==9;
    const float bias=roughness;
    roughness=surfaceQuality>=3.?(vegetation?lerp(.73,.55,saturate(height)):lerp(.87,.68,saturate(height))):
        layer==8?.66:layer==9?.85:.77;
    if(bias!=0.)roughness=clamp(roughness+bias,.38,.96);
    if(surfaceQuality<=0.)return;
    dx*=invBody;dy*=invBody;
    float3 a=cross(dy,n),b=cross(n,dx);
    float det=dot(dx,a);
    if(abs(det)<1.e-12)return;
    float3 gradient=sign(det)*(ddx(height)*a+ddy(height)*b);
    float fade=1.-smoothstep(.028,.22,max(length(dx),length(dy)));
    float strength=layer==8?.028:layer==9?.018:layer==1?.016:.025;
    float3 slope=strength*(surfaceQuality>=3.0?1.45:1.)*fade*gradient/max(abs(det),1.e-12);
    slope*=min(1.,.65/max(length(slope),1.e-6));
    normal=normalize(n-slope*.75);
}
#endif
)HLSL";
}
