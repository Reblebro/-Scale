#pragma once
#include "world.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <istream>
#include <limits>
#include <locale>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif
namespace campaign_save {
inline constexpr std::uintmax_t MaxBytes=512ull*1024*1024;
enum class Commit { Failed, Replaced, NeedsDirectorySync };
inline bool regularWithinLimit(const std::filesystem::path& path,
                               std::uintmax_t maximum=MaxBytes){
    std::error_code error;
    if(!std::filesystem::is_regular_file(path,error)||error)return false;
    const auto size=std::filesystem::file_size(path,error);
    return !error&&size>0&&size<=maximum;
}
enum class Source { Missing, Ready, Unreadable };
inline Source source(const std::filesystem::path& path){
    std::error_code error;
    const auto stat=std::filesystem::status(path,error);
    if(error==std::errc::no_such_file_or_directory ||
       (!error&&stat.type()==std::filesystem::file_type::not_found))return Source::Missing;
    if(error || !std::filesystem::is_regular_file(stat))return Source::Unreadable;
    const auto bytes=std::filesystem::file_size(path,error);
    return !error&&bytes>0&&bytes<=MaxBytes?Source::Ready:Source::Unreadable;
}
inline bool validPosition(Vec p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
           p.x>=-2048&&p.x<2048&&p.z>=-2048&&p.z<2048&&p.y>=0&&p.y<ForestWorldHeight;
}
inline bool acceptedHeader(std::string_view header){
    // Windows text files can be opened on Linux after copying a campaign.
    if(!header.empty()&&header.back()=='\r')header.remove_suffix(1);
    return header=="FRONTIER 3"||header=="FRONTIER 4"||header=="FRONTIER 5"||
           header=="FRONTIER 6"||header=="FRONTIER 7";
}
inline bool readHeader(std::istream& in,std::string& header){
    // All supported headers fit including a CR from a Windows text file.
    char line[12]{};
    if(!in.getline(line,sizeof(line)))return false;
    header.assign(line,std::size_t(in.gcount()-(in.eof()?0:1)));
    if(!header.empty()&&header.back()=='\r')header.pop_back();
    return acceptedHeader(header);
}
inline std::int64_t inventoryUnits(std::int64_t units){
    // Never discard an entire saved stack merely because a long-running
    // machine or loot path briefly pushed it over the normal cap.
    return std::clamp<std::int64_t>(units,0,999999LL*FullBlock);
}
inline bool atEnd(std::istream& in){
    in>>std::ws;
    return in.eof()&&!in.bad();
}
#ifndef _WIN32
inline bool flushDescriptor(int fd){
    if(fd<0)return false;
    int result;
    do result=::fsync(fd);while(result==-1&&errno==EINTR);
    ::close(fd);
    return result==0;
}
#endif
inline Commit commit(const std::filesystem::path& stage,const std::filesystem::path& target,bool durable=true){
    if(!regularWithinLimit(stage))return Commit::Failed;
#ifdef _WIN32
    if(!durable)return ::MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING)?
        Commit::Replaced:Commit::Failed;
    const auto file=::CreateFileW(stage.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return Commit::Failed;
    const bool flushed=::FlushFileBuffers(file)!=0;
    ::CloseHandle(file);
    if(!flushed||!::MoveFileExW(stage.c_str(),target.c_str(),
                                MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return Commit::Failed;
    return Commit::Replaced;
#else
    if(durable&&!flushDescriptor(::open(stage.c_str(),O_RDWR|O_CLOEXEC)))return Commit::Failed;
    std::error_code error;
    std::filesystem::rename(stage,target,error);
    if(error)return Commit::Failed;
    if(!durable)return Commit::Replaced;
    const auto parent=target.has_parent_path()?target.parent_path():std::filesystem::path{"."};
    return flushDescriptor(::open(parent.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC))?
        Commit::Replaced:Commit::NeedsDirectorySync;
#endif
}
inline bool preserveLegacyBackup(const std::filesystem::path& path){
    namespace fs=std::filesystem;
    if(path.empty()||source(path)!=Source::Ready)return true;
    std::ifstream in(path,std::ios::binary);
    std::string header;
    if(!readHeader(in,header)||header=="FRONTIER 7")return true;
    in.close();
    auto backup=path;backup+=".pre-0.6.0";
    const auto state=source(backup);
    if(state==Source::Ready){
        std::ifstream previous(backup,std::ios::binary);
        return readHeader(previous,header)&&header!="FRONTIER 7";
    }
    if(state!=Source::Missing)return false;
    // The caller holds the world lock. Publish only a complete, flushed
    // backup. A partially copied staging file from a previous shutdown
    // does not block a later retry.
    const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
    for(int i=0;i<16;++i){
        auto folder=backup;folder+=".pending-"+std::to_string(tick)+"-"+std::to_string(i);
        std::error_code error;
        if(!fs::create_directory(folder,error)){
            if(error&&error!=std::errc::file_exists)return false;
            continue;
        }
        const auto stage=folder/"world.save";
        struct Cleanup{
            const fs::path& file;
            const fs::path& directory;
            ~Cleanup(){
                std::error_code ignored;
                fs::remove(file,ignored);
                fs::remove(directory,ignored);
            }
        } cleanup{stage,folder};
        if(!fs::copy_file(path,stage,fs::copy_options::none,error))return false;
        return commit(stage,backup)==Commit::Replaced;
    }
    return false;
}

}
