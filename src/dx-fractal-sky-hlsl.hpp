#pragma once

namespace dxfractal {
// Append AFTER WorldMaterialHlsl. Keep weather simulation on the CPU using
// the actual replay's view state. cloudPhase is GL-style world-anchored
// xy low bank, zw high cirrus (each cycle normalized to one).
// Debris retains the same GL sightline/convex face intersections. Bounded
// loops exclude distant candidates; shade only the winning hit, with no
// implicit texture gradients inside a variable-trip HLSL loop.
inline constexpr char SkyFieldHlsl[]=R"HLSL(
float3 dxSkyHash(float2 p) {
    float3 q=frac(p.xyx*float3(.1031,.1030,.0973));
    q+=dot(q,q.yxz+33.33);
    return frac((q.xxy+q.yzz)*q.zyx);
}
float dxSkyStars(float2 coordinate,float2 footprint,float frequency,float rarity) {
    // Integer longitudinal wrapping prevents a seam at atan2's meridian.
    float2 site=coordinate*frequency;
    float2 cell=floor(site);
    cell.x=cell.x-floor(cell.x/frequency)*frequency;
    float3 attributes=dxSkyHash(cell);
    float2 center=.20+.60*attributes.xy;
    float distanceToStar=length(frac(site)-center);
    float feather=clamp(max(footprint.x,footprint.y)*frequency,.018,.108);
    float keep=1.0-smoothstep(.40,1.5,max(footprint.x,footprint.y)*frequency);
    return (1.0-smoothstep(.025,.045+feather,distanceToStar))*attributes.z*
           (attributes.z>=rarity?keep:0.);
}
float dxRiftNoise(float y) {
    float i=floor(y);
    return lerp(dxSkyHash(float2(i,77.)).x,dxSkyHash(float2(i+1.,77.)).x,frac(y));
}
float dxRiftEdge(float y) {
    return (dxRiftNoise(y*6.3+14.)-.5)*.36+(dxRiftNoise(y*19.+8.)-.5)*.12+
           (dxRiftNoise(y*47.+31.)-.5)*.035;
}
float dxSkyNoise(float3 p) {
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
    return geologyVolume.Sample(geologySampler,p);
#else
    return dxNoise(p*22.0).x+.5; // standalone shader diagnostic, not parity path
#endif
}
float dxCloudOctave(float2 uv,float layer,float2 dx,float2 dy) {
#if defined(DX_FRACTAL_SHARED_GEOLOGY)
    return geologyVolume.SampleGrad(geologySampler,float3(uv,layer),float3(dx,0.),float3(dy,0.));
#else
    float attenuation=1.0-smoothstep(.45,1.55,max(length(dx),length(dy))*32.0);
    float a=sin(dxTau*dot(uv,float2(11.,6.))+layer*54.0);
    float b=sin(dxTau*dot(uv,float2(-7.,17.))+layer*27.0);
    float c=sin(dxTau*dot(uv,float2(19.,-11.))+layer*35.0);
    float d=sin(dxTau*dot(uv,float2(-13.,-9.))+layer*91.0);
    return .5+(.17*a+.14*b+.10*c+.08*d)*attenuation;
#endif
}
float3 dxPlanetCrust(float3 hit,float3 key) {
    float3 q=hit+float3(.23,.41,.12);
    float rock=dxSkyNoise(q*.16),ridge=dxSkyNoise(q*.73+float3(.11,rock*.07,.29));
    float grit=dxSkyNoise(q*2.7),coarse=.57*rock+.31*ridge+.12*grit;
    float relief=1.;
    float3 n=dxUnit(hit,float3(0,0,1));
    [unroll] for(int i=0;i<7;++i){
        float3 h=dxSkyHash(float2((float)i+8.,37.));
        float3 c=dxUnit(float3(h.xy*2.0-1.0,.38+.70*h.z),float3(0,0,1));
        float radius=.078+.12*h.z,d=length(hit-c)/radius;
        if(d<1.3){
            float bowl=1.0-smoothstep(.15,.94,d);
            float rim=1.0-smoothstep(.035,.22,abs(d-1.0));
            relief=relief*(1.0-.37*bowl)+.20*rim;
            n=dxUnit(n+(c-hit)*(.42*bowl/radius-.26*rim/radius),n);
        }
    }
    float lit=saturate(dot(dxUnit(n+float3((ridge-.5)*.23,(grit-.5)*.15,0.),n),key));
    float3 stone=lerp(float3(.20,.16,.15),float3(.64,.42,.30),smoothstep(.23,.77,coarse));
    return stone*(.07+1.10*lit)*relief+float3(.019,.026,.042)*(1.0-lit)+
           float3(.22,.11,.045)*pow(1.0-saturate(n.z),4.0)*lit;
}
float4 dxSplitPlanet(float3 ray,float day,float quality,float overcast) {
    const float3 plane=float3(.4833,.4214,-.7674);
    float4 result=float4(0,0,0,0);
    float front=dot(ray,plane);
    if(front>.70 && ray.y>0.0){
        float3 side=normalize(cross(float3(0,1,0),plane)),up=cross(plane,side);
        float2 p=float2(dot(ray,side),dot(ray,up))/(quality==0.0?.405:.442*max(front,.01));
        float3 rock=float3(0,0,0);
        float nearest=-10.0;
        const float3 key=float3(.81,.44,.38);
        [unroll] for(int plate=0;plate<2;++plate){
            const float3 offset=plate==0?float3(-.13,.065,.025):float3(.16,-.095,-.16);
            float2 q=p-offset.xy;
            float r2=dot(q,q);
            if(r2<1.0){
                float extent=sqrt(1.0-r2);
                float edge=dxRiftEdge(q.y),gap=.085+.055*dxRiftNoise(q.y*4.8+9.0);
                float cut=(edge+(plate==0?-gap:gap)-q.x-.74*q.y)/.52;
                float lo=plate==0?-extent:max(-extent,cut);
                float hi=plate==0?min(extent,cut):extent;
                if(hi>lo && hi+offset.z>nearest){
                    float3 hit=float3(q,hi);
                    if(plate==0 && cut<extent){
                        float slope=(dxRiftEdge(q.y+.002)-dxRiftEdge(q.y-.002))/.004;
                        float direct=saturate(dot(normalize(float3(1.,.74-slope,.52)),key));
                        float depth=saturate(1.0-length(hit));
                        float3 strata=hit*float3(4.1,8.2,3.6);
                        float coarse=dxSkyNoise(strata*.28+float3(.17,.39,.53));
                        float grit=dxSkyNoise(strata*.95);
                        float seam=1.0-smoothstep(.022,.070,abs(dxSkyNoise(strata*.66)-.5));
                        float lava=exp(-depth*13.0)*(.24+.76*smoothstep(.32,.77,coarse))*(.25+.60*seam)+.44*exp(-depth*62.0);
                        rock=lerp(float3(.022,.032,.047),float3(.16,.12,.09),coarse)*(.32+.30*direct)*(.65+.55*grit);
                        rock+=float3(1.,.19,.022)*lava*1.25+float3(.85,.46,.08)*lava*lava*.72;
                    }else{
                        rock=dxPlanetCrust(hit,key);
                        float fault=abs(q.x+.74*q.y+.52*hi-edge)-gap;
                        float lip=exp(-max(0.,fault)*64.0);
                        float vein=(1.-smoothstep(.012,.045,abs(dxSkyNoise(hit*2.6)-.5)))*exp(-max(0.,fault)*7.);
                        rock+=float3(1.,.23,.035)*(lip*.76+vein*.24);
                    }
                    nearest=hi+offset.z;
                }
            }
        }
        int debris=-1;
        float3 debrisHit=float3(0,0,0),debrisHash=float3(0,0,0),debrisNormal=float3(0,0,1);
        [loop] for(int i=0;i<16;++i){
            float3 h=dxSkyHash(float2((float)i+14.,72.));
            float direction=i<9?-1.:1.;
            float y=direction*(.38+.99*h.x);
            float2 center=float2(-.74*y+dxRiftEdge(y)+(.35+(float)((uint)i%3u)*.12)*(h.y-.5)*2.,y);
            float size=i<4?.075+.055*h.z:.021+.045*h.z;
            if(i<2){center=float2(i==0?-.94:1.12,i==0?.86:-.28);size=.105+.04*h.z;}
            if(i==2){center=float2(1.29,.39);size=.066;}
            if(i==3){center=float2(1.46,.06);size=.047;}
            if(i==4){center=float2(1.18,-.55);size=.055;}
            if(i==5){center=float2(1.41,-.38);size=.030;}
            float2 d=(p-center)/size;
            if(dot(d,d)>2.3)continue;
            float c=cos(h.y*dxTau),sn=sin(h.y*dxTau);
            float2 a=float2(c*d.x-sn*d.y,sn*d.x+c*d.y);
            float low=-1.2,high=1.2;
            float3 n=float3(0,0,1);
            [loop] for(int j=0;j<10;++j){
                float az=(float)j*2.39996323+h.z*2.;
                float nz=j<5?.43+.11*(float)((uint)j%3u):-.47-.09*(float)((uint)j%3u);
                float3 face=float3(cos(az),sin(az),nz);
                float reach=.72+.20*dxSkyHash(float2((float)i,(float)j)).x;
                float z=(reach-dot(face.xy,a))/nz;
                if(nz>0.){if(z<high){high=z;n=normalize(face);}}
                else low=max(low,z);
            }
            float z=high*size+.23+.22*h.x;
            if(low<high && z>nearest){
                debrisNormal=normalize(float3(c*n.x+sn*n.y,-sn*n.x+c*n.y,n.z));
                debrisHit=float3(a,high);
                debrisHash=h;
                debris=i;
                nearest=z;
            }
        }
        if(debris>=0){
            float lit=max(0.,dot(debrisNormal,key));
            float grit=dxSkyNoise(debrisHit*.35+debrisHash);
            float coarse=dxSkyNoise(debrisHit*.13+debrisHash*.7);
            rock=lerp(float3(.041,.046,.059),float3(.49,.31,.21),lit)*(.54+.30*grit+.37*coarse);
            if(debris<4)rock+=float3(.52,.10,.012)*pow(max(0.,-debrisNormal.y),4.);
        }
        if(nearest>-9.0){
            float night=1.0-smoothstep(.09,.58,day);
            float reflected=dot(rock,float3(.2126,.7152,.0722));
            float heat=clamp(rock.r-rock.g*1.45,0.,.8);
            float3 dim=float3(.022,.032,.053)+reflected*float3(.17,.225,.31)+heat*float3(.16,.033,.005);
            rock+=float3(.14,.012,.002)*smoothstep(.055,.24,heat)*smoothstep(.30,.52,ray.y)*day;
            float opacity=lerp(.99,quality==0.0?.76:lerp(.91,.30,overcast),day)*smoothstep(0.,.075,ray.y);
            if(quality>=2.0)opacity*=exp(-3.9*smoothstep(.45,.88,day)*(1.-smoothstep(.12,.37,ray.y)));
            result=float4(lerp(rock,dim,night),opacity);
        }
    }
    return result;
}
)HLSL"
    R"HLSL(float3 dxFractalSkyField(float3 ray,float3 sunDirection,float3 sky,float elapsed,
                         float quality,float daylight,float twilight,float overcast,float4 cloudPhase,bool dayCycle=true) {
    ray=dxUnit(ray,float3(0,1,0));
    float3 solar=dayCycle?dxUnit(sunDirection,float3(0,1,0)):normalize(float3(.42,.61,.67));
    float3 moon=dayCycle?-solar:float3(-.474,.449,-.757);
    float day=saturate(daylight),h=saturate(ray.y),sun=saturate(dot(ray,solar));
    float horizon=smoothstep(0.,.115,h)*(1.0-smoothstep(.12,.58,h));
    float sunset=dayCycle?1.0-smoothstep(.06,.47,abs(solar.y)):0.;
    float3 zenith=lerp(float3(.075,.24,.45),float3(.12,.27,.49),sunset);
    float3 warm=lerp(float3(.46,.61,.70),float3(.93,.45,.23),sunset*(.24+.76*sun*sun));
    float3 daySky=lerp(lerp(sky,zenith,smoothstep(0.,.82,h)),warm,horizon*(.18+.65*sunset));
    float3 airVeil=float3(.16,.064,.022)*twilight*pow(sun,4.0);
    daySky+=lerp(airVeil,lerp(float3(.23,.14,.03),float3(.56,.17,.035),twilight)*
                 pow(sun,12.0),smoothstep(0.,.12,h));
    daySky+=float3(1.,.79,.44)*smoothstep(.9992,.9998,sun)*smoothstep(-.06,.04,solar.y);
    float3 night=lerp(sky,float3(.004,.011,.032),smoothstep(0.,.80,h))+airVeil*(1.0-smoothstep(0.,.12,h));
    float starVisibility=1.0-smoothstep(.095,.48,day);
    float longitude=atan2(ray.z,ray.x)/dxTau+.5;
    float2 coordinate=float2(longitude,asin(clamp(ray.y,-1.0,1.0))/3.14159265+.5);
    float2 dx=ddx(coordinate),dy=ddy(coordinate);
    dx.x-=round(dx.x);dy.x-=round(dy.x);
    float2 footprint=abs(dx)+abs(dy);
    if(ray.y>0.0 && day<.999){
        float galactic=abs(dot(ray,normalize(float3(.56,.55,-.65))));
        float band=1.0-smoothstep(.024,.35,galactic);
        float dust=1.;
        if(quality>=2. && band>.04){
            float stained=dxSkyNoise(ray*.12+float3(.26,.37,.51));
            float knots=dxSkyNoise(ray*.42+float3(.39,.13,.19));
            dust=.35+1.15*smoothstep(.25,.78,.72*stained+.28*knots);
        }
        night+=float3(.046,.051,.079)*band*band*dust*smoothstep(0.,.19,h)*starVisibility;
        float stars=dxSkyStars(coordinate,footprint,270.0,.91)*.62;
        stars+=dxSkyStars(coordinate+float2(.13,-.04),footprint,850.0,.960-band*.021)*(.19+.35*band);
        night+=float3(.76,.87,1.0)*stars*smoothstep(0.,.14,h)*starVisibility;
        float proximity=saturate(dot(ray,moon));
        float disk=smoothstep(.99910,.99922,proximity);
        float shade=smoothstep(-.009,.006,dot(ray-moon,float3(-.44,.22,.74)));
        night+=float3(.12,.16,.24)*pow(proximity,100.0);
        night=lerp(night,float3(.64,.69,.75)*(.28+.72*shade),disk);
    }
    float3 air=lerp(night,daySky,day);
    float4 planet=dxSplitPlanet(ray,day,quality,overcast);
    float3 celestialDelta=(planet.rgb-air)*planet.a;
    float3 outputColor=air+celestialDelta;
    // Exactly the captured, world-relative GL phases; no second time drift.
    float2 low=ray.xz*(.044/sqrt(ray.y*ray.y+.0049));
    float2 high=ray.xz*(.058/max(ray.y,.068))*float2(.54,1.8)+cloudPhase.zw;
    float2 lowDx=ddx(low),lowDy=ddy(low),highDx=ddx(high),highDy=ddy(high);
    float transmission=1.;
    if(quality>0.0 && ray.y>.006){
        float fade=smoothstep(.065,.17,ray.y);
        float haze=smoothstep(-.11,.13,solar.y)*(1.0-smoothstep(.14,.48,solar.y));
        float highNoise=.78*dxCloudOctave(high,.61,highDx,highDy)+
                        .22*dxCloudOctave(high*3.,.43,highDx*3.,highDy*3.);
        float cirrus=smoothstep(.45,.79,highNoise)*fade*.38;
)HLSL"
    R"HLSL(        float3 nightInk=float3(.038,.055,.090)+float3(.11,.14,.22)*pow(max(0.,dot(ray,moon)),12.0);
        float3 highInk=lerp(float3(.73,.81,.90),float3(.95,.52,.30),haze*(.45+.55*sun));
        float cirrusAlpha=cirrus*(.60+.40*day);
        transmission=1.-cirrusAlpha;
        outputColor=lerp(outputColor,lerp(nightInk,highInk,day),cirrusAlpha);
        if(quality>=2.0){
            float2 key=lerp(moon.xz,solar.xz,smoothstep(.15,.55,day))*.010;
            float cloudTransmission=1.;
            float3 scattered=float3(0,0,0);
            int layers=quality>=3.0?5:3;
            [loop] for(int i=0;i<5;++i){
                if(i>=layers)break;
                float t=((float)i+.5)/(float)layers;
                float depth=lerp(.72,1.32,t);
                float2 q=low*depth+cloudPhase.xy;
                float2 qDx=lowDx*depth,qDy=lowDy*depth;
                float layer=.15+.18*t;
                float broad=dxCloudOctave(q,layer,qDx,qDy);
                float folds=dxCloudOctave(q*3.,.33+.10*t,qDx*3.,qDy*3.);
                float shape=.72*broad+.28*folds;
                if(quality>=3.)shape=.89*shape+.11*dxCloudOctave(q*7.,.70+.12*t,qDx*7.,qDy*7.);
                float profile=sin(t*3.14159265);
                float density=smoothstep(.42-.12*overcast,.65-.09*overcast,shape)*profile;
                float ahead=dxCloudOctave(q+key,layer,qDx,qDy);
                float rim=saturate(.48+(broad-ahead)*2.9);
                float silver=(1.-smoothstep(.48,.69,shape))*pow(sun,5.);
                float body=saturate(.12+.62*rim+.50*silver);
                float3 tint=lerp(float3(.17,.25,.37),float3(.98,.96,.91),body);
                tint=lerp(tint,float3(1.,.49,.23)*(.43+.57*body),haze*(.40+.60*sun));
                tint=lerp(tint,float3(.62,.73,.79),exp(-ray.y*5.)*.20*(1.-haze));
                tint=lerp(tint,float3(.39,.48,.57)*(.83+.17*rim),overcast*.69);
                float3 cloudNight=nightInk*(.38+.62*rim);
                float optical=density*fade*(1.10+2.10*overcast+.42*exp(-ray.y*5.))/(float)layers;
                float alpha=1.-exp(-optical);
                scattered+=cloudTransmission*alpha*lerp(cloudNight,tint,day);
                cloudTransmission*=1.-alpha;
            }
            transmission*=cloudTransmission;
            float3 shaft=lerp(float3(.09,.13,.20),float3(.48,.30,.12),haze);
            scattered+=shaft*pow(sun,12.)*(1.-cloudTransmission)*cloudTransmission*day*.42;
            outputColor=outputColor*cloudTransmission+scattered;
        }
    }
    if(planet.a>0. && quality>0. && day>.50){
        // Weather attenuates celestial contrast, not the atmospheric ink.
        float opticalDepth=smoothstep(.50,.86,day)*
            ((1.-transmission)*3.2+overcast*2.7*smoothstep(.02,.24,h)+.08/max(.18,h));
        outputColor-=celestialDelta*(transmission*(1.-exp(-opticalDepth)));
    }
    return outputColor;
}

)HLSL";

// Append once to the common native replay prefix. No resource registers are
// owned here: the caller passes the exact canopy depth map and comparison sampler.
inline constexpr char AtmosphereHlsl[]=R"HLSL(
float3 dxWeatherAir(float3 color,float3 ray,float travel,float3 sunDirection,float twilight,
                    float4 fieldWeather,float4 mistPhase) {
    if(fieldWeather.x<=0. || travel<=.01)return color;
    float y=fieldWeather.y,dy=ray.y;
    const float low=-.3,high=10.8;
    float start=0.,end=min(travel,fieldWeather.z);
    if(abs(dy)>1.e-4){
        float a=(low-y)/dy,b=(high-y)/dy;
        start=max(start,min(a,b));end=min(end,max(a,b));
    }else if(y<=low||y>=high)return color;
    float span=end-start;
    if(span<=0.)return color;
    float a=start+span*.23,b=start+span*.71;
    float2 q=float2(dot(ray.xz,float2(.092,.048)),dot(ray.xz,float2(-.041,.083)));
    float2 phase=q*float2(a,b)+mistPhase.xy;
    float left=smoothstep(low,low+1.3,y+a*dy)*(1.-smoothstep(2.4,high,y+a*dy));
    float right=smoothstep(low,low+1.3,y+b*dy)*(1.-smoothstep(2.4,high,y+b*dy));
    float mass=span*(left*(.64+.27*sin(phase.x))+right*(.64+.27*sin(phase.y)))*.5;
    float blend=min(.61,1.-exp2(-fieldWeather.x*mass*.12));
    float facing=pow(max(0.,dot(ray,sunDirection)),3.);
    float3 colorDay=lerp(float3(.54,.65,.67),float3(.84,.65,.45),twilight*(.16+.59*facing));
    float3 tint=lerp(float3(.060,.100,.147),colorDay,mistPhase.z);
    return lerp(color,tint,blend);
}
float3 dxCanopyAir(float3 ray,float travel,float2 glStylePixel,
                    Texture2D<float> canopyDepth,SamplerComparisonState compareDepth,
                    float3 shadowOffset,float3 sunDirection,float3 sunRight,float3 sunUp,
                    float shadowRadius,int canopySteps,float shadowWeight,float twilight,
                    float4 fieldWeather,float4 mistPhase) {
    if(canopySteps<=0 || shadowRadius<=0. || travel<.15 || shadowWeight<.001)return float3(0,0,0);
    canopySteps=min(canopySteps,32);
    float limit=min(travel,45.);
    int steps=min(canopySteps,max(2,(int)ceil((float)canopySteps*limit/45.)));
    float stepLength=limit/(float)steps;
    float jitter=frac(52.9829189*frac(dot(glStylePixel,float2(.06711056,.00583715))));
    float first=(.20+.60*jitter)*stepLength;
    float3 p=ray*first+shadowOffset;
    float3 uv=float3(float2(dot(p,sunRight),dot(p,sunUp))/(2.*shadowRadius)+.5,
                     .5-dot(p,sunDirection)/200.);
    float3 advance=float3(dot(ray,sunRight)/(2.*shadowRadius),
        dot(ray,sunUp)/(2.*shadowRadius),-dot(ray,sunDirection)/200.)*stepLength;
    float attenuation=exp(-first*.032),decay=exp(-stepLength*.032);
    float3 last=uv+advance*(float)(steps-1);
    bool interior=all(min(uv,last)>float3(.0701,.0701,.0001)) &&
                  all(max(uv,last)<float3(.9299,.9299,.9999));
    float sum=0.;
    [loop] for(int i=0;i<steps;++i,uv+=advance,attenuation*=decay){
        float edge=1.;
        if(!interior){
            edge=1.-smoothstep(.43,.49,max(abs(uv.x-.5),abs(uv.y-.5)));
            if(edge<=0. || uv.z<=0. || uv.z>=1.)continue;
        }
        sum+=canopyDepth.SampleCmpLevelZero(compareDepth,uv.xy,uv.z-.0008)*edge*attenuation;
    }
    float phase=.43+.57*pow(max(dot(ray,sunDirection),0.),3.);
    float brightness=.025;
    if(fieldWeather.x>0.){
        float lowSun=smoothstep(.075,.23,mistPhase.w)*(1.-smoothstep(.27,.52,mistPhase.w));
        brightness*=1.+2.5*lowSun*fieldWeather.x*(1.-.66*fieldWeather.w);
    }
    return lerp(float3(1.,.81,.48),float3(1.,.46,.20),twilight)*
        sum*stepLength*brightness*phase*shadowWeight;
}

)HLSL";
}
