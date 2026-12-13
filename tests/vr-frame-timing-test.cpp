#include "../src/vr-frame-timing.hpp"
#include <cassert>
#include <iostream>

int main(){
    using namespace scalevr;
    FrameTiming frame;
    frame.finish(FrameOutcome::submitted,14'000'000,13'888'889);
    frame.finish(FrameOutcome::submitted,8'000'000,11'111'111);
    frame.finish(FrameOutcome::submitted,2'000'000,0);
    frame.finish(FrameOutcome::runtimeSkip,99'000'000,13'888'889);
    frame.finish(FrameOutcome::invalidViews,99'000'000,13'888'889);
    frame.finish(FrameOutcome::imageWait,99'000'000,13'888'889);
    assert(frame.frames==6&&frame.submitWall.count==3);
    assert(frame.runtimeSkips==1&&frame.invalidViews==1&&frame.imageWaits==1);
    assert(frame.submitOverBudget==1&&frame.submitWall.meanMs()==8.&&frame.submitWall.peakMs==14.);

    GpuQueryQueue<2> q;
    std::array<bool,2> ready{};
    unsigned reads=0, polls=0, checks=0, disjointOn=0;
    auto available=[&](std::size_t i){++polls;return ready[i];};
    auto read=[&](std::size_t i){assert(ready[i]);++reads;return (i+1)*1'000'000;};
    auto disjoint=[&]{return ++checks==disjointOn;};
    assert(q.collect(available,read,disjoint).count==0&&checks==0&&polls==0);
    assert(q.start()==0);
    assert(!q.start()); // GL allows only one active query for this target.
    assert(q.collect(available,read,disjoint).count==0&&polls==0);
    q.finish(0);
    assert(q.start()==1); q.finish(1);
    assert(!q.start()); // A full queue drops instrumentation, never waits.
    assert(q.collect(available,read,disjoint).count==0&&reads==0&&polls==2);
    ready[1]=true;
    auto batch=q.collect(available,read,disjoint);
    assert(batch.count==1&&batch.meanMs()==2.&&reads==1);
    assert(q.start()==1); q.finish(1);
    ready[0]=true; disjointOn=checks+1;
    assert(q.collect(available,read,disjoint).count==0&&reads==1);

    assert(q.start()==0); q.finish(0);
    assert(q.start()==1); q.finish(1);
    ready[1]=false; disjointOn=checks+2;
    assert(q.collect(available,read,disjoint).count==0&&reads==2); // after read
    ready[1]=true;
    assert(q.collect(available,read,disjoint).count==0&&reads==2);
    assert(q.start()==0); q.finish(0);
    q.invalidate(); // activity lost visibility with an in-flight sample
    assert(q.collect(available,read,disjoint).count==0&&reads==2);

    assert(q.start()==0); q.finish(0);
    assert(q.start()==1); q.finish(1);
    batch=q.collect(available,read,disjoint);
    assert(batch.count==2&&batch.meanMs()==1.5&&batch.peakMs==2.);
    std::cout<<"PASS frame outcomes, per-frame period, no blocking reads, bounded GPU slots and disjoint handling\n";
}
