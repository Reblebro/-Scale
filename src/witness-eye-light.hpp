#pragma once
#include <algorithm>
#include <cmath>
namespace witnesseye {
inline double smooth(double a,double b,double v){
    const double x=std::clamp((v-a)/(b-a),0.0,1.0);
    return x*x*(3.0-2.0*x);
}
// Brightness is contained within the eye's frontal iris. The pupil stays dark,
// the sclera stays dim, and the skull retains complete depth occlusion.
inline float milkWhite(double theta,bool clouded){
    const double pupil=clouded?.072:.17;
    return float((clouded?.34:.23)*smooth(pupil*.95,pupil*2.4,theta)*
                 (1.-smooth(clouded?.51:.58,clouded?.88:.99,theta)));
}
// A dead eye has almost no self-light. The wet cornea reads through specular
// reflection, not through a bright milky disk.
inline float emissive(bool clouded){return clouded?.13f:.10f;}
}
