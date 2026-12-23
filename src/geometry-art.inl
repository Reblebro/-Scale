// Shared CPU geometry definitions: included in exactly one renderer translation unit per target.
void Geometry::triangle(Vec a,Vec b,Vec c,int material,Color shade,float repeat) {
    const Vec crossProduct=cross(b-a,c-a);
    const double area=length(crossProduct);
    if(area==0)return;
    const Vec n=crossProduct/area;
    int axis=0;
    if(std::abs(n.y)>std::abs(n.x))axis=1;
    if(std::abs(n.z)>std::abs(n[axis]))axis=2;
    const int u=(axis+1)%3,v=(axis+2)%3;
    const double phaseU=std::floor(a[u]*repeat),phaseV=std::floor(a[v]*repeat);
    for(Vec p:{a,b,c}) points.push_back({float(p.x),float(p.y),float(p.z),
        float(n.x),float(n.y),float(n.z),float(p[u]*repeat-phaseU),float(p[v]*repeat-phaseV),
        float(material),shade.r,shade.g,shade.b});
}
void Geometry::quad(Vec a,Vec b,Vec c,Vec d,int m,Color shade,float repeat) {
    triangle(a,b,c,m,shade,repeat);triangle(a,c,d,m,shade,repeat);
}
void Geometry::face(Vec o,double size,int side,int material,Color shade) {
    int axis=side/2,a=(axis+1)%3,b=(axis+2)%3;
    Vec p=o,q,r,s;
    if(side%2) p[axis]+=size;
    q=r=s=p; q[a]+=size; r[a]+=size; r[b]+=size; s[b]+=size;
    if(side%2) quad(p,q,r,s,material,shade,float(1/size));
    else quad(p,s,r,q,material,shade,float(1/size));
}
void Geometry::box(Vec lo,Vec hi,int material,Color shade) {
    for(int side=0;side<6;side++) {
        int axis=side/2,a=(axis+1)%3,b=(axis+2)%3;
        Vec p=lo,q,r,s;
        if(side%2)p[axis]=hi[axis];
        q=r=s=p; q[a]=hi[a];r[a]=hi[a];r[b]=hi[b];s[b]=hi[b];
        if(side%2) quad(p,q,r,s,material,shade,2);
        else quad(p,s,r,q,material,shade,2);
    }
}
void Geometry::tube(Vec from,Vec to,double radius,int material,Color shade,int sides) {
    if(sides<=0)return;
    const Vec dir=unit(to-from);
    if(length(dir)<0.5) return;
    const Vec x=unit(cross(dir,std::abs(dir.y)<0.85?Vec{0,1,0}:Vec{1,0,0}));
    const Vec y=cross(dir,x);
    const float repeat=float(0.8/radius);
    const auto edge=[&](int i){
        const double a=2*Pi*i/sides;
        return (x*std::cos(a)+y*std::sin(a))*radius;
    };
    auto p=edge(0);
    for(int i=0;i<sides;i++) {
        const auto q=edge(i+1);
        quad(from+p,from+q,to+q,to+p,material,shade,repeat);
        triangle(from,from+q,from+p,material,shade,repeat);
        triangle(to,to+p,to+q,material,shade,repeat);
        p=q;
    }
}
void Geometry::stone(Vec position,double radius,int material,Color shade,int rings,int sides) {
    if(rings<=0 || sides<=0)return;
    using Angle=std::array<double,2>;
    // Most detail meshes (including fish eyes) have only a handful of
    // sides. Keep those on the stack, while supporting larger model meshes.
    std::array<Angle,33> small;
    std::vector<Angle> extra;
    const auto sampleCount=std::size_t(sides)+1;
    Angle* azimuth=small.data();
    if(sampleCount>small.size()){extra.resize(sampleCount);azimuth=extra.data();}
    for(std::size_t i=0;i<sampleCount;++i){
        const double lon=2*Pi*double(i)/sides;
        azimuth[i]={std::cos(lon),std::sin(lon)};
    }
    const auto latitude=[&](int i){
        const double lat=Pi*i/rings;
        return Angle{std::sin(lat),std::cos(lat)};
    };
    const auto point=[&](const Angle& lat,const Angle& lon){
        return position+Vec{lat[0]*lon[0],lat[1],lat[0]*lon[1]}*radius;
    };
    const float repeat=float(0.7/radius);
    auto upper=latitude(0);
    for(int y=0;y<rings;++y){
        const auto lower=latitude(y+1);
        auto a=point(upper,azimuth[0]),b=point(lower,azimuth[0]);
        for(int x=0;x<sides;++x){
            const auto c=point(lower,azimuth[x+1]),d=point(upper,azimuth[x+1]);
            quad(a,b,c,d,material,shade,repeat);
            a=d;b=c;
        }
        upper=lower;
    }
}
