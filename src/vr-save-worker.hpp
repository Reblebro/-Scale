#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace scalevr {
// One writer and at most one newer pending snapshot. The disk callback runs
// without the mailbox lock and never sees the live world or the XR session.
template<class Snapshot>
class SaveWorker {
    struct Job {std::uint64_t generation;Snapshot data;};
    std::function<bool(const Snapshot&)> write;
    std::mutex mutex;
    std::condition_variable available;
    std::optional<Job> pending;
    std::uint64_t inFlight=0,latest=0;
    std::atomic<std::uint64_t> saved{0};
    bool closing=false;
    std::thread worker;

    void run(){
        std::unique_lock lock(mutex);
        for(;;){
            available.wait(lock,[&]{return pending.has_value()||closing;});
            if(!pending)return;
            Job job=std::move(*pending);
            pending.reset();
            inFlight=job.generation;
            lock.unlock();
            bool ok=false;
            try{ok=write(job.data);}catch(...){/* Leave this generation eligible for retry. */}
            lock.lock();
            if(ok)saved.store(job.generation,std::memory_order_release);
            inFlight=0;
        }
    }
public:
    explicit SaveWorker(std::function<bool(const Snapshot&)> writer)
        :write(std::move(writer)),worker([this]{run();}){}
    SaveWorker(const SaveWorker&)=delete;
    SaveWorker& operator=(const SaveWorker&)=delete;
    ~SaveWorker(){
        {std::lock_guard lock(mutex);closing=true;}
        available.notify_one();
        if(worker.joinable())worker.join(); // Only at app teardown.
    }
    std::uint64_t savedGeneration()const{return saved.load(std::memory_order_acquire);}
    bool submit(std::uint64_t generation,Snapshot data){
        {
            std::lock_guard lock(mutex);
            if(closing||generation<latest||generation<=savedGeneration()||generation<=inFlight
               ||(pending&&generation<=pending->generation))return false;
            pending.emplace(Job{generation,std::move(data)});
            latest=generation;
        }
        available.notify_one();
        return true;
    }
};
}
