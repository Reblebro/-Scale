#include "../src/vr-save-worker.hpp"
#include "../src/vr-world.hpp"
#include <cassert>
#include <chrono>
#include <iostream>

using namespace scalevr;
using namespace std::chrono_literals;
using State=LabWorld::SaveSnapshot;
template<class Check> void eventually(Check check){
    const auto until=std::chrono::steady_clock::now()+5s;
    while(!check()){
        assert(std::chrono::steady_clock::now()<until);
        std::this_thread::sleep_for(1ms);
    }
}
struct Gate {
    std::mutex mutex;
    std::condition_variable cv;
    bool entered=false,open=false;
    void block(){
        std::unique_lock lock(mutex);
        entered=true;cv.notify_all();
        if(!cv.wait_for(lock,5s,[&]{return open;}))throw std::runtime_error("test gate timed out");
    }
    void waitForEntry(){
        std::unique_lock lock(mutex);
        assert(cv.wait_for(lock,5s,[&]{return entered;}));
    }
    void release(){
        {std::lock_guard lock(mutex);open=true;}
        cv.notify_all();
    }
};
int main(){
    auto dir=std::filesystem::temp_directory_path()/("scale-vr-save-worker-"+std::to_string(getpid()));
    assert(std::filesystem::create_directory(dir));
    const auto path=dir/"world.txt";
    LabWorld live,loaded;
    assert(live.save(path));
    Gate first, newest;
    std::vector<int> writes;
    const Vec head{};
    const auto dig=[&]{assert(live.edit({5,0,5},-1,head));assert(live.saveDirty);};
    {
        SaveWorker<State> worker([&](const State& data){
            writes.push_back(data.resources);
            if(data.resources==1)first.block();
            if(data.resources==4)newest.block();
            return data.save(path);
        });
        dig();assert(worker.submit(live.saveGeneration,live.snapshot()));
        first.waitForEntry();
        // Queue several edits while the writer is blocked, without any disk
        // wait on the caller. Only the newest pending generation may survive.
        for(int i=0;i<3;i++){dig();assert(worker.submit(live.saveGeneration,live.snapshot()));}
        assert(!worker.submit(4,live.snapshot()));
        assert(!worker.submit(2,live.snapshot()));
        assert(worker.savedGeneration()==0&&loaded.load(path)&&loaded.resources==0);
        first.release();
        newest.waitForEntry();
        assert(worker.savedGeneration()==1&&live.saveGeneration==4&&live.saveDirty);
        assert(loaded.load(path)&&loaded.resources==1);
        newest.release();
        // Teardown must drain the latest queued/in-flight save.
    }
    assert((writes==std::vector<int>{1,4}));
    assert(loaded.load(path)&&loaded.encode()==live.encode());
    const auto temp=path.string()+".tmp";
    assert(std::filesystem::create_directory(temp)); // Make fopen fail safely.
    std::atomic<int> tries=0;
    {
        SaveWorker<State> worker([&](const State& data){
            bool ok=data.save(path);++tries;return ok;
        });
        dig();assert(worker.submit(live.saveGeneration,live.snapshot()));
        eventually([&]{return tries.load()==1;});
        assert(worker.savedGeneration()==0&&loaded.load(path)&&loaded.resources==4);
        assert(std::filesystem::remove(temp));
        assert(!worker.submit(4,live.snapshot()));
        eventually([&]{return worker.submit(live.saveGeneration,live.snapshot());});
        eventually([&]{return worker.savedGeneration()==5;});
        assert(!worker.submit(5,live.snapshot()));
    }
    assert(tries==2&&loaded.load(path)&&loaded.resources==5&&loaded.valid());
    Gate finish;
    {
        SaveWorker<State> worker([&](const State& data){
            if(data.resources==6)finish.block();
            return data.save(path);
        });
        dig();assert(worker.submit(live.saveGeneration,live.snapshot()));finish.waitForEntry();
        dig();assert(worker.submit(live.saveGeneration,live.snapshot()));finish.release();
        // The last job might still be waiting in the mailbox at destruction.
    }
    assert(loaded.load(path)&&loaded.resources==7&&loaded.valid());
    assert(!std::filesystem::exists(temp));
    std::filesystem::remove_all(dir);
    std::cout<<"PASS background save, bounded coalescing, old-ack isolation, preserved file, retry, and teardown drain\n";
}
