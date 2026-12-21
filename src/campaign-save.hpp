#pragma once
#include "world.hpp"
#include <filesystem>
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
}
