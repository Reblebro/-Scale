#include "../src/input-config-write.hpp"
#include <atomic>
#include <cassert>
#include <fstream>
#include <latch>
#include <thread>

int main(int argc,char** argv){
    namespace fs=std::filesystem;
    assert(argc==2);
    const fs::path folder(argv[1]);
    assert(fs::is_directory(folder)&&fs::is_empty(folder));
    const auto file=folder/"controls.cfg";
    const auto read=[&](){
        std::ifstream bytes(file,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(bytes),{});
    };
    assert(input_config::save(file,[](auto& o){o<<"original";}));
    std::latch entered(1),allowFinish(1);
    bool firstSaved=false;
    std::thread writer([&]{
        firstSaved=input_config::save(file,[&](auto& o){
            o<<"first ";o.flush();
            entered.count_down();
            allowFinish.wait();
            o<<"complete";
        });
    });
    entered.wait();
    // While one writer has flushed a partial value, the existing setting is
    // intact and another independent writer can commit a complete update.
    assert(read()=="original");
    assert(input_config::save(file,[](auto& o){o<<"second complete";}));
    assert(read()=="second complete");
    allowFinish.count_down();
    writer.join();
    assert(firstSaved&&read()=="first complete");
    assert(std::distance(fs::directory_iterator(folder),fs::directory_iterator{})==1);
    // Failed write and failed replacement leave both the old file and the
    // staging directory clean; neither masks the failure as a valid save.
    assert(!input_config::save(file,[](auto& o){o<<"partial";o.setstate(std::ios::badbit);}));
    assert(read()=="first complete");
    const auto directory=folder/"not-a-file";
    fs::create_directory(directory);
    assert(!input_config::save(directory,[](auto& o){o<<"cannot replace directory";}));
    assert(fs::is_directory(directory)&&fs::is_empty(directory));
    assert(std::distance(fs::directory_iterator(folder),fs::directory_iterator{})==2);
}
