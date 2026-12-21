#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace input_config {
namespace fs=std::filesystem;

// Both controls formats use a per-writer sibling staging file. An atomic
// directory creation reserves a distinct slot even across game processes;
// only the closed, complete file is renamed into the user's configuration.
template<class Emit>
bool save(const fs::path& file,Emit emit){
    if(file.empty())return true;
    std::error_code err;
    if(!file.parent_path().empty())fs::create_directories(file.parent_path(),err);
    if(err)return false;
    static std::atomic<std::uint64_t> serial{};
    const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
    for(int retry=0;retry<32;++retry){
        auto stage=file;
        stage+=".pending-"+std::to_string(tick)+"-"+std::to_string(serial++);
        if(!fs::create_directory(stage,err)){
            if(err && err!=std::errc::file_exists)return false;
            continue;
        }
        const auto pending=stage/"mapping";
        struct Cleanup{
            const fs::path& pending;
            const fs::path& stage;
            ~Cleanup(){
                std::error_code ignored;
                fs::remove(pending,ignored);
                fs::remove(stage,ignored);
            }
        } cleanup{pending,stage};
        std::ofstream output(pending);
        if(!output)return false;
        emit(output);
        output.close();
        if(!output)return false;
        fs::rename(pending,file,err);
        return !err;
    }
    return false;
}
}
