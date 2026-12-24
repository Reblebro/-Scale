#pragma once
// Bounded GLES3 lab presentation. Water geometry and the authoritative
// swim/residency/collision ownership are unchanged. Two eyes share one clock.
namespace scalevr::realism {
inline constexpr const char* Vertex=R"GLES(#version 300 es
layout(location=0) in vec3 p;
layout(location=1) in vec3 color;
out vec3 tint;
out vec3 point;
uniform mat4 m;
void main(){point=p;tint=color;gl_Position=m*vec4(p,1.);}
)GLES";
inline constexpr const char* Fragment=R"GLES(#version 300 es
precision highp float;
in vec3 tint;
in vec3 point;
uniform vec2 fogCenter;
uniform float fogRadius;
uniform vec3 fogTint;
uniform vec3 eye;
uniform float clockSeconds;
uniform float wet,dread,witnessInvScale,faunaShadowOpacity;
uniform int materialMode; // 0 controls/rig, 1 terrain, 2 water, 3 miniature, 4 shroud, 5 Witness bone, 6 contact shadow, 7 fauna
out vec4 c;
vec3 waveNormal(vec2 p){
    float t=clockSeconds;
    float x=.105*cos(dot(p,vec2(.91,.53))+t*1.7)+.048*cos(dot(p,vec2(2.31,-1.24))+t*2.7);
    float z=.078*cos(dot(p,vec2(-.43,1.1))+t*1.3)+.041*cos(dot(p,vec2(1.4,2.7))-t*3.1);
    return normalize(vec3(x,1.,z));
}
vec3 waterColumn(vec3 color,float travel){
    vec3 scatter=vec3(.026,.15,.21);
    vec3 trans=exp2(-vec3(.185,.085,.052)*min(travel,80.));
    return mix(scatter,color,trans);
}
void main(){
    if(materialMode==6){c=vec4(.012,.014,.016,clamp(tint.r*faunaShadowOpacity,0.,.83));return;}
    float f=fogRadius>0.0?smoothstep(fogRadius*.72,fogRadius,length(point.xz-fogCenter)):0.;
    vec3 color=tint;
    float alpha=1.;
    // Render derivative normals only on actual solid surfaces, never on
    // controller lines, wrist UI, or transformed articulated proxy meshes.
    if(materialMode==1||materialMode==3||materialMode==4||materialMode==5||materialMode==7){
        vec3 n=cross(dFdx(point),dFdy(point));
        float area=length(n);
        if(area>1.e-10){
            n/=area;if(!gl_FrontFacing)n=-n;
            float sun=max(0.,dot(n,normalize(vec3(.45,.82,.35))));
            float rock=sin(point.x*18.+point.y*7.+point.z*9.)*sin(point.z*23.-point.x*5.);
            float resolved=1.-smoothstep(.02,.17,max(length(dFdx(point)),length(dFdy(point))));
            color*=.69+.32*sun+.045*rock*resolved;
            if(materialMode==3){
                // Lab meshes use authored pigmentation, not desktop atlas IDs.
                // Restrict transmission to green thin growth and amber resin.
                vec3 v=normalize(eye-point+vec3(0.,.000001,0.));
                vec3 l=normalize(vec3(.45,.82,.35));
                float nv=dot(n,v),nl=dot(n,l),vl=dot(v,l);
                float warm=smoothstep(.09,.32,tint.r-tint.b)*smoothstep(.03,.20,tint.r-tint.g);
                float leaf=smoothstep(.06,.23,tint.g-tint.r)*smoothstep(.04,.20,tint.g-tint.b);
                float thickness=mix(.30,.58,warm),back=max(0.,-nl*(nv<0.?-1.:1.));
                float forward=max(0.,-vl),bent=clamp(forward-.45*abs(nv),0.,1.),rim=1.-min(abs(nv),1.);
                float interior=exp(-thickness/(.32+.68*abs(nv)))*
                    ((.28+.72*forward*forward)*back+.70*bent*bent*bent*(.25+.75*back)+.32*rim*rim*back);
                vec3 glow=interior*2.1*(vec3(1.35,.43,.055)*warm+vec3(.72,1.05,.23)*leaf);
                color+=glow/(1.+glow*.42);
            }
            if(materialMode==7){
                vec3 q=point*1000.;
                float pores=.5+.5*sin(q.x*29.+q.z*17.)*sin(q.y*33.-q.z*21.);
                float visible=1.-smoothstep(.035,.25,max(length(dFdx(q)),length(dFdy(q))));
                color*=1.-.19*smoothstep(.62,.95,pores)*visible;
                vec3 v=normalize(eye-point+vec3(0.,.000001,0.)),h=normalize(v+normalize(vec3(.45,.82,.35)));
                float rim=.08+.92*pow(1.-abs(dot(n,v)),5.);
                color+=vec3(.40,.43,.46)*rim*(.055+.38*pow(max(0.,dot(n,h)),32.)*sun);
            }
            if(materialMode==4||materialMode==5){
                float awe=smoothstep(4.,48.,witnessInvScale);
                float gray=dot(color,vec3(.2126,.7152,.0722));
                float rim=pow(1.-abs(dot(n,normalize(eye-point+vec3(0.,.000001,0.)))),3.);
                color=mix(color,vec3(gray*.52,gray*.55,gray*.62),awe*.86);
                color+=vec3(.065,.078,.105)*rim*awe*(.32+.68*sun);
            }
            if(wet>.5){
                float caustic=pow(.5+.5*sin(point.x*3.7+point.z*4.4+clockSeconds*1.6)*
                    sin(point.z*4.1-point.x*2.5-clockSeconds),4.);
                color+=vec3(.07,.14,.13)*caustic*max(0.,n.y)*resolved;
            }
        }
    }else if(materialMode==2){
        vec3 N=waveNormal(point.xz);
        vec3 V=normalize(eye-point+vec3(0.,.0001,0.));
        float fresnel=.025+.975*pow(1.-abs(dot(V,N)),5.);
        float spec=pow(max(0.,dot(N,normalize(V+normalize(vec3(.45,.82,.35))))),40.);
        color=mix(vec3(.025,.21,.31),vec3(.27,.46,.57),fresnel)+vec3(.42,.39,.30)*spec*.34;
        alpha=mix(.31,.80,fresnel);
        if(wet>.5)color=mix(color,vec3(.07,.25,.29),.55);
    }
    if(materialMode==4)alpha=.70;
    color=mix(color,fogTint,f);
    if(materialMode!=0)color=mix(color,vec3(dot(color,vec3(.27,.56,.17)))*vec3(.75,.85,1.),dread*.50);
    if(wet>.5&&materialMode!=0)color=waterColumn(color,length(eye-point));
    c=vec4(color,alpha);
}
)GLES";
inline constexpr const char* SkyVertex=R"GLES(#version 300 es
out vec2 uv;
void main(){uv=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(uv*2.-1.,0.,1.);}
)GLES";
inline constexpr const char* SkyFragment=R"GLES(#version 300 es
precision highp float;
in vec2 uv;out vec4 c;
uniform vec4 tangents;
uniform vec3 forwardRay,rightRay,upRay;
uniform float clockSeconds,wet,dread;
float hash21(vec2 p){p=fract(p*vec2(.1031,.11369));p+=dot(p,p+19.19);return fract(p.x*p.y*15.5453);}
float noise2(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
return mix(mix(hash21(i),hash21(i+vec2(1.,0.)),f.x),mix(hash21(i+vec2(0.,1.)),hash21(i+1.),f.x),f.y);}
void main(){
    vec3 ray=normalize(forwardRay+rightRay*mix(tangents.x,tangents.y,uv.x)+upRay*mix(tangents.z,tangents.w,uv.y));
    float h=max(0.,ray.y);
    vec3 horizon=vec3(.48,.60,.65),zenith=vec3(.10,.26,.44);
    vec3 color=mix(horizon,zenith,pow(h,.49));
    vec3 sun=normalize(vec3(.45,.82,.35));float facing=max(0.,dot(ray,sun));
    color+=vec3(.48,.32,.14)*pow(facing,17.)*.45+vec3(1.,.78,.44)*smoothstep(.9991,.9998,facing);
    if(ray.y>.015){
        vec2 p=ray.xz/max(.11,ray.y)*2.1+vec2(clockSeconds*.009,clockSeconds*.004);
        float d=.55*noise2(p)+.28*noise2(p*2.14)+.17*noise2(p*4.33);
        // Fade unresolved cloud projection as the view approaches the
        // horizon. The same altitude weight covers both cloud layers so
        // high wisps cannot become vertical bands between low clouds.
        float altitude=smoothstep(.055,.22,ray.y);
        float cap=smoothstep(.51,.72,d)*altitude;
        float high=smoothstep(.66,.88,noise2(p*.64+vec2(3.,11.))*.65+noise2(p*1.8)*.35)*.31*altitude;
        vec3 cloud=mix(vec3(.40,.47,.51),vec3(.96,.91,.79),clamp(.24+.72*facing+.23*d,0.,1.));
        color=mix(color,cloud,clamp(cap+high,0.,1.));
    }
    if(wet>.5)color=mix(vec3(.025,.14,.22),vec3(.10,.29,.36),h);
    color=mix(color,vec3(dot(color,vec3(.27,.56,.17)))*vec3(.75,.85,1.),dread*.50);
    c=vec4(color,1.);
}
)GLES";
}
