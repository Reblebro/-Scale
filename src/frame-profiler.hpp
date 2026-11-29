#pragma once
// A small, opt-in frame pacing log to diagnose CPU/render stalls without
// assuming a GPU-bound workload. In particular, the microscopic district
// builder can be CPU-bound even on an RTX 5060. No filesystem I/O per frame.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ostream>
#include <vector>

namespace graphicsbackend {
class FrameProfiler {
    std::vector<double> frames;
    double accumulated=0.0,elapsedTotal=0.0;
public:
    void record(double elapsed,int scale,std::ostream& out){
        // Preserve real frame intervals, including a 5-second stall.
        if(!std::isfinite(elapsed) || elapsed<0)return;
        frames.push_back(elapsed*1000.0);
        accumulated+=elapsed;
        if(accumulated<1.0)return;
        std::sort(frames.begin(),frames.end());
        const std::size_t p95=std::min(frames.size()-1,std::size_t(std::ceil(frames.size()*.95))-1);
        const double sum=accumulated;
        const double mean=sum*1000.0/frames.size();
        elapsedTotal+=sum;
        out<<elapsedTotal<<','<<frames.size()<<','<<(frames.size()/sum)<<','
           <<mean<<','<<frames[p95]<<','<<frames.back()<<','<<scale<<'\n';
        frames.clear();accumulated=0;
    }
    static constexpr const char* header(){
        return "elapsed_s,frames,avg_fps,mean_frame_ms,p95_frame_ms,worst_frame_ms,render_scale_percent\n";
    }
};
}
