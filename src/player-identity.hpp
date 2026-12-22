#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <istream>
#include <ostream>
#include <filesystem>
#include <fstream>
#include <string>

namespace identity {
// Stable slot IDs. Bit zero is always unlocked. All cosmetics are visual only.
enum Slot { Sleeve, Gloves, SlotCount };
struct Wardrobe {
    unsigned unlocked[SlotCount]{1,1};
    int equipped[SlotCount]{};
    bool owns(int slot,int variant) const {
        return slot>=0 && slot<SlotCount && variant>=0 && variant<2 &&
            (unlocked[slot] & (1u<<variant));
    }
    bool equip(int slot,int variant){
        if(!owns(slot,variant))return false;
        equipped[slot]=variant;return true;
    }
    bool unlock(int slot,int variant){
        if(slot<0 || slot>=SlotCount || variant<0 || variant>=2)return false;
        unlocked[slot]|=1u<<variant;return equip(slot,variant);
    }
    int mesh() const {
        return (owns(Sleeve,equipped[Sleeve])?equipped[Sleeve]:0)+
            2*(owns(Gloves,equipped[Gloves])?equipped[Gloves]:0);
    }
    bool same(const Wardrobe& other) const {
        for(int i=0;i<SlotCount;i++)
            if(unlocked[i]!=other.unlocked[i] || equipped[i]!=other.equipped[i])return false;
        return true;
    }
    void normalize(){
        for(int slot=0;slot<SlotCount;++slot){
            unlocked[slot]=(unlocked[slot]&3u)|1u;
            if(!owns(slot,equipped[slot]))equipped[slot]=0;
        }
    }
    void write(std::ostream& out) const {
        auto state=*this;
        state.normalize();
        out<<"wardrobe1 "<<state.unlocked[0]<<" "<<state.unlocked[1]<<" "
           <<state.equipped[0]<<" "<<state.equipped[1]<<"\n";
    }
    bool read(std::istream& in){
        unsigned a,b;int c,d;
        if(!(in>>a>>b>>c>>d) || a>3 || b>3)return false;
        in>>std::ws;
        if(!in.eof())return false;
        unlocked[0]=(a&3u)|1u;unlocked[1]=(b&3u)|1u;
        equipped[0]=owns(0,c)?c:0;equipped[1]=owns(1,d)?d:0;return true;
    }
    void inheritUnlocks(const Wardrobe& other){
        for(int i=0;i<SlotCount;i++)unlocked[i]|=other.unlocked[i]&3u;
    }
};
inline std::filesystem::path profile(const std::filesystem::path& save){
    // Explicit custom save filenames retain their local wardrobe only; the
    // registered world library shares its character profile.
    if(save.empty() || save.filename()!="world.save")return {};
    auto root=save.parent_path();
    if(root.parent_path().filename()=="worlds")root=root.parent_path().parent_path();
    return root/"character.wardrobe";
}
inline bool loadProfile(const std::filesystem::path& path,Wardrobe& state){
    if(path.empty())return false;
    std::error_code error;
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,error))||error)return false;
    std::ifstream in(path);std::string key;Wardrobe next;
    if(!(in>>key) || key!="wardrobe1" || !next.read(in))return false;
    // A world commit can succeed immediately before an interrupted profile
    // commit. Preserve the newly purchased equipment in that world; existing
    // globally known slots still follow the shared character's selection.
    for(int slot=0;slot<SlotCount;++slot){
        const int variant=state.equipped[slot];
        if(state.owns(slot,variant) && !next.owns(slot,variant))
            next.unlock(slot,variant);
    }
    next.inheritUnlocks(state);state=next;return true;
}
inline bool saveProfile(const std::filesystem::path& path,Wardrobe state){
    if(path.empty())return true;
    state.normalize();
    std::error_code error;
    const auto original=std::filesystem::symlink_status(path,error);
    if(error && error!=std::errc::no_such_file_or_directory)return false;
    const bool present=std::filesystem::exists(original);
    // Fail closed for unreadable, malformed, newer-schema or nonregular
    // profiles. The campaign save already retains the local wardrobe.
    if(present && !std::filesystem::is_regular_file(original))return false;
    Wardrobe previous;
    if(present){
        if(!loadProfile(path,previous))return false;
        state.inheritUnlocks(previous);
        // World autosaves run every seven seconds. Unchanged appearance
        // must not generate another profile write or replace the file.
        if(state.same(previous))return true;
    }
    // Use a staging directory on the same volume and claim its name
    // exclusively. Old .tmp files and another publisher's staged bytes are
    // not ours to open, truncate, or discard.
    static std::atomic<unsigned long long> serial{};
    const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
    for(int attempt=0;attempt<8;++attempt){
        auto stage=path;
        stage+=".stage-"+std::to_string(tick)+"-"+std::to_string(serial.fetch_add(1,std::memory_order_relaxed));
        error.clear();
        if(!std::filesystem::create_directory(stage,error)){
            if(error&&error!=std::errc::file_exists)return false;
            continue;
        }
        const auto pending=stage/"wardrobe";
        std::ofstream out(pending);
        if(out)state.write(out);
        out.close();
        bool saved=false;
        if(out){
            error.clear();
            std::filesystem::rename(pending,path,error);
            saved=!error;
        }
        std::error_code clean;
        std::filesystem::remove(pending,clean);
        std::filesystem::remove(stage,clean);
        return saved;
    }
    return false;
}
// Fixed-resource exchange: whole blocks only, checked before any mutation.
inline bool exchange(std::int64_t& source,std::int64_t& target,std::int64_t cost,std::int64_t reward,std::int64_t cap){
    if(&source==&target || cost<=0 || reward<=0 || cap<reward || source<cost || target<0 || target>cap-reward)return false;
    source-=cost;target+=reward;return true;
}
}
