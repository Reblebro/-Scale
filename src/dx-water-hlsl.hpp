#pragma once
namespace dxwater {
inline constexpr char Hlsl[]=R"HLSL(
void dxCapturedOceanShear(inout float2 p,inout float2 ax,inout float2 ay,float2 dx,float2 dy,
                          float2 k,float phase,float amplitude){
    float2 fx=ax*dx.x+ay*dx.y,fy=ax*dy.x+ay*dy.y;
    float keep=1.-smoothstep(.38,1.90,max(abs(dot(k,fx)),abs(dot(k,fy))));
    float2 side=float2(-k.y,k.x)*(amplitude/length(k));
    float phaseAt=dot(k,p)+phase;
    p+=side*(sin(phaseAt)*keep);
    float2 slope=side*(cos(phaseAt)*keep);
    ax+=slope*dot(k,ax);ay+=slope*dot(k,ay);
}
float2 dxCapturedOcean(float2 p,float2 dx,float2 dy,out float4 crest,out float2 micro){
    float2 ax=float2(1,0),ay=float2(0,1);
    dxCapturedOceanShear(p,ax,ay,dx,dy,float2(.36,.19),replayWaterCurl.x,2.12);
    dxCapturedOceanShear(p,ax,ay,dx,dy,float2(-.31,.57),replayWaterCurl.y,1.36);
    dxCapturedOceanShear(p,ax,ay,dx,dy,float2(.79,-.49),replayWaterCurl.z,.58);
    float2 fx=ax*dx.x+ay*dx.y,fy=ax*dy.x+ay*dy.y;
    const float4 kx=float4(.9550,-.9899,-.7464,2.3169),kz=float4(.3288,.9151,-1.6372,-.6322);
    const float2 sx=float2(-.6656,-3.0657),sz=float2(3.1356,-2.9844);
    float4 retain=1.-smoothstep(.43,2.14,max(abs(kx*fx.x+kz*fx.y),abs(kx*fy.x+kz*fy.y)));
    float2 fineRetain=1.-smoothstep(.42,2.13,max(abs(sx*fx.x+sz*fx.y),abs(sx*fy.x+sz*fy.y)));
    float4 phase=kx*p.x+kz*p.y+replayWaterChop;
    float2 fine=sx*p.x+sz*p.y+replayWaterFineCaustic.xy;
    crest=sin(phase)*retain;
    micro=sin(fine)*fineRetain;
    float4 harmonicWindow=1.-smoothstep(.43,2.14,2.*max(abs(kx*fx.x+kz*fx.y),abs(kx*fy.x+kz*fy.y)));
    float4 coarseSlope=cos(phase)*retain*float4(.055,.063,.058,.038)
        +cos(2.*phase+.37)*harmonicWindow*float4(.012,.009,.014,.007);
    float2 footprint=max(abs(sx*fx.x+sz*fx.y),abs(sx*fy.x+sz*fy.y));
    float2 cap2=1.-smoothstep(.42,2.13,2.*footprint);
    float2 cap3=1.-smoothstep(.42,2.13,3.*footprint);
    float2 fineSlope=cos(fine)*fineRetain*float2(.044,.037)
        +cos(2.*fine+float2(.41,-.28))*cap2*float2(.052,.043)
        +cos(3.*fine+float2(.83,.17))*cap3*float2(.026,.021);
    float2 slope=float2(
        dot(coarseSlope,float4(.94552,-.73428,-.41482,.96473))+dot(fineSlope,float2(-.20765,-.71654)),
        dot(coarseSlope,float4(.32557,.67885,-.90991,-.26323))+dot(fineSlope,float2(.97820,-.69755)));
    slope=float2(dot(ax,slope),dot(ay,slope));
    return slope/(1.+2.25*dot(slope,slope));
}
float2 dxCapturedCapillary(float2 p,float frequency,float2 phase,float2 dx,float2 dy){
    float2 k0=float2(6.1,3.7)*frequency,k1=float2(-3.9,7.2)*frequency;
    float2 fx=float2(dot(dx,k0),dot(dx,k1)),fy=float2(dot(dy,k0),dot(dy,k1));
    float2 fade=1.-smoothstep(.45,2.25,max(abs(fx),abs(fy)));
    float2 slopes=cos(float2(dot(p,k0),dot(p,k1))+phase)*fade;
    return float2(.855004,.518622)*slopes.x*.105+float2(-.476283,.879291)*slopes.y*.075;
}
float3 dxCapturedWaterColumn(float3 radiance,float path,float fog,float relativeY) {
    float3 extinction=fieldExtinction.xyz;
    float3 scattered=skyColor.rgb;
    if(replayWaterMist.w<-.5){
        float a=max(0.,replayWaterControl.w),b=max(0.,replayWaterControl.w-relativeY);
        float depth=(smoothstep(.55,7.5,a)+4.*smoothstep(.55,7.5,.5*(a+b))+smoothstep(.55,7.5,b))/6.;
        extinction=lerp(float3(.198,.080,.055),float3(.285,.159,.104),depth);
        float deeper=clamp(depth-smoothstep(.55,7.5,a),-.7,.7);
        scattered=lerp(skyColor.rgb,max(float3(.004,.010,.023),skyColor.rgb*float3(.35,.27,.70)),max(0.,deeper));
        scattered+=float3(.011,.044,.041)*max(0.,-deeper)*sunAndAmbient.w;
    }
    return lerp(lerp(scattered,radiance,exp2(-path*extinction)),skyColor.rgb,smoothstep(fog*.80,fog,path));
}
bool dxOmitInternalWater(float2 uv,float quality,bool underwater){
    return quality>=2.&&underwater&&uv.y<=-63.5&&uv.y>=-64.5;
}
float3 dxCapturedWater(float3 surface,float3 geometry,float2 uv,float3 surfaceDx,float3 surfaceDy,
        float fog,float distanceToEye,bool submerged,float3 farAir,out float3 reflectionNormal){
    float travel=length(surface),ambient=sunAndAmbient.w;
    float3 eye=-surface/max(travel,.0001);
    float3 sky=skyColor.rgb,sun=replayWaterSun.xyz,N=geometry;
    float2 dx=surfaceDx.xz,dy=surfaceDy.xz,p=surface.xz;
    float4 crest=0.;
    float2 micro=0.;
    bool organic=replayWaterCurl.w>1.&&abs(geometry.y)>.65;
    if(abs(geometry.y)>.65){
        float2 slope=float2(0.,0.);
        if(organic)slope=dxCapturedOcean(p,dx,dy,crest,micro);
        else{
            const float3 kx=float3(.67,-1.37,5.7),kz=float3(.39,1.75,2.8);
            float3 filtered=1.-smoothstep(.45,2.25,max(abs(kx*dx.x+kz*dx.y),abs(kx*dy.x+kz*dy.y)));
            float3 slopes=cos(kx*p.x+kz*p.y+replayWaterLow.xyz)*filtered*float3(.10,.035,.009);
            slope=float2(dot(slopes,kx),dot(slopes,kz));
        }
        if(replayWaterControl.z>0.){
            float2 ripples=dxCapturedCapillary(p,replayWaterControl.x,replayWaterRipple.xy,dx,dy);
            if(replayWaterControl.y>0.)ripples=lerp(ripples,
                dxCapturedCapillary(p,replayWaterControl.x*4.,replayWaterRipple.zw,dx,dy),replayWaterControl.y);
            slope+=ripples*replayWaterControl.z;
        }
        N=normalize(float3(-slope.x,1.,-slope.y));
    }
    reflectionNormal=N;
    float facing=abs(dot(N,eye));
    float3 result=float3(0.,0.,0.);
    if(submerged){
        float window=smoothstep(.60,.71,facing);
        float3 water=lerp(float3(.015,.12,.18),float3(.26,.51,.55),window)*(.36+.64*ambient);
        result=dxCapturedWaterColumn(water*(.94+.12*window),travel,fog,surface.y);
    }else{
    float grazing=1.-facing,grazing2=grazing*grazing;
    float fresnel=.0204+.9796*grazing2*grazing2*grazing;
    float reflectionY=abs(reflect(-eye,N).y);
    float3 skyReflection=lerp(sky,sky*float3(.39,.63,.83),smoothstep(0.,.70,reflectionY));
    if(organic){
        float horizon=(1.-smoothstep(.035,.52,reflectionY))*fresnel;
        skyReflection=lerp(skyReflection,sky*float3(1.12,1.07,1.015),horizon*.70);
    }
    float3 body=lerp(float3(.009,.058,.087),float3(.035,.28,.325),saturate(ambient));
    float3 halfVector=normalize(eye+normalize(sun)+1e-6);
    float lit=smoothstep(.02,.27,sun.y)*smoothstep(.32,.65,ambient);
    float glint=pow(max(0.,dot(N,halfVector)),organic?86.:56.)*lit;
    if(uv.y<-120.&&geometry.y>.65){
        float bed=saturate((uv.y+128.-.0001)/.9999);
        if(bed>0.)body=lerp(body,float3(.16,.24,.19)*(.18+.82*ambient),bed*.67);
        if(organic&&bed>0.){
            float focus=saturate(.39+dot(crest,float4(.18,.22,.16,.11))+dot(micro,float2(.11,.09)));
            focus*=focus;focus*=focus;
            body+=float3(.105,.132,.095)*focus*bed*lit*(1.-fresnel)*.48;
        }
    }
    float3 color=lerp(body,skyReflection,fresnel)+waterSunTint.rgb*glint*.55;
    if(organic){
        float ridge=smoothstep(.26,.89,dot(crest,float4(.34,.27,.24,.15)));
        float lace=smoothstep(.12,.83,abs(micro.x*micro.y));
        color+=skyReflection*(.025+.12*ridge)*lace*(.36+.64*fresnel)*lit;
    }
    if(replayWaterLunar.w>0.&&geometry.y>.65){
        float3 halfMoon=normalize(eye+replayWaterLunar.xyz+1e-6);
        float shine=max(0.,dot(N,halfMoon));
        shine*=shine;shine*=shine;shine*=shine;
        color+=float3(.12,.20,.34)*replayWaterLunar.w*shine*shine*(.42+.58*fresnel);
    }
    if(geometry.y>.65&&ambient<.72){
        float dusk=1.-smoothstep(.45,.72,ambient);
        [loop] for(int i=0;i<int(fieldFlags.z);++i){
            float3 delta=fieldLamps[i].xyz-surface;
            float d2=dot(delta,delta);
            float r2=fieldLamps[i].w<0.?DX_TRAIL_RADIUS_SQUARED:30.303;
            if(delta.y<=0.||d2>=r2||d2<.0001)continue;
            float3 H=normalize(delta*rsqrt(d2)+eye+1e-6);
            float fall=1.-d2/r2;
            float power=abs(fieldLamps[i].w)*fall*fall/(1.+.12*d2);
            float spec=max(0.,dot(N,H));spec*=spec;spec*=spec;spec*=spec;
            color+=fieldTints[i].rgb*min(power,1.5)*spec*spec*spec*.75*dusk;
        }
    }
    if(uv.y<-120.&&uv.x>0.&&geometry.y>.65){
        const float2 roll=float2(.67,.39),flecks=float2(5.7,2.8);
        float bands=dot(p,roll)+replayWaterLow.x,detail=dot(p,flecks)+replayWaterLow.z;
        float drift=sin(bands);
        float width=max(abs(dot(dx,flecks)),abs(dot(dy,flecks)));
        float scatter=lerp(.45,.5+.5*sin(detail+drift*.9),1.-smoothstep(.55,1.80,width));
        float shore=saturate(uv.x),swash=smoothstep(.65+.10*drift,.94+.035*drift,shore);
        float viewFade=1.-smoothstep(.07,.32,max(length(dx),length(dy)));
        if(organic){
            // Irregular reef-side swash is a filtered, multi-directional
            // envelope, not a single bright crest glued to a voxel edge.
            float pulse=dot(crest,float4(.31,.24,.22,.13))+dot(micro,float2(.06,.04));
            float broken=clamp(.48+.19*crest.x*crest.z+.19*crest.y+.12*crest.w+dot(micro,float2(.15,-.14)),0.,1.);
            float shoreWidth=max(.035,fwidth(shore));
            swash=smoothstep(.46+.057*pulse-shoreWidth,.92+.014*pulse+shoreWidth,shore);
            scatter=clamp(.28+.66*broken+.09*pulse,0.,1.);
            // Optical coverage of the verified shallow sand/bed signal.
            // Fade into the bed without changing opaque geometry, collision,
            // or introducing an unverified scene-color transparency pass.
            float bed=clamp((uv.y+128.-.0001)/.9999,0.,1.);
            float feather=smoothstep(.64,.98,bed)*smoothstep(.35,.94,shore);
            float3 sand=lerp(float3(.065,.085,.078),float3(.36,.35,.25),smoothstep(.18,.95,ambient));
            color=lerp(color,sand,feather*.78*(1.-.60*fresnel));
            swash*=1.-.64*feather;
        }
        float foam=swash*(.18+.68*smoothstep(.22,.88,scatter))*viewFade;
        float3 fizz=lerp(float3(.081,.13,.16),float3(.62,.81,.78),smoothstep(.18,.92,ambient));
        if(organic)fizz=lerp(fizz,float3(.56,.58,.48)*(.20+.80*ambient),.55);
        color=lerp(color,fizz,foam*.74);
    }
    float fogAmount=smoothstep(fog*.44,fog,distanceToEye);
    float3 ray=surface/max(travel,.0001),farColor=sky;
    if(replayWaterWeather.x>0.&&fogAmount>0.){
        float scatter=pow(max(0.,dot(ray,sun)),4.);
        farColor+=farAir+float3(.16,.064,.022)*replayWaterSun.w*scatter;
    }
    result=dxWeatherAir(lerp(color,farColor,fogAmount),ray,lerp(travel,replayWaterWeather.z,fogAmount),
        sun,replayWaterSun.w,replayWaterWeather,replayWaterMist);
    }
    return result;
}
float3 dxProjectedWater(float3 relativePoint,float3 dx3,float3 dy3,float3 normal,float tag,int layer,
                        float directLight){
    float depth=replayWaterControl.w-relativePoint.y;
    float3 sun=replayWaterSun.xyz;
    if(replayWaterCurl.w<.5||tag<=.25||layer==8||layer==9||depth<=0.||depth>=8.||sun.y<=.06)
        return float3(0,0,0);
    float2 tilt=sun.xz*(.55/max(.25,sun.y));
    float2 p=relativePoint.xz+depth*tilt,dx=dx3.xz-dx3.y*tilt,dy=dy3.xz-dy3.y*tilt;
    const float2 a=float2(4.1,2.7),b=float2(-3.6,4.9);
    float2 extent=max(abs(float2(dot(dx,a),dot(dx,b))),abs(float2(dot(dy,a),dot(dy,b))));
    float2 fade=1.-smoothstep(.45,2.25,extent);
    float2 wave=cos(float2(dot(p,a),dot(p,b))+replayWaterFineCaustic.zw);
    float crest=saturate(.5+.25*dot(fade,wave));
    if(replayWaterCurl.w>1.){
        float4 crossing;float2 fine;
        dxCapturedOcean(p,dx,dy,crossing,fine);
        crest=saturate(.46+dot(crossing,float4(.17,.20,.18,.13))+dot(fine,float2(.11,.09)));
    }
    float focus=crest*crest;focus*=focus;
    if(replayWaterCurl.w>1.)focus=lerp(focus,pow(smoothstep(.29,.88,crest),2.4),.76);
    float gain=(1.-smoothstep(0.,8.,depth))*smoothstep(.06,.40,sun.y);
    gain*=max(0.,dot(normal,sun))*sunAndAmbient.w*directLight;
    return float3(.49,.72,.64)*focus*gain*.82;
}
)HLSL";
}
