#pragma once
#include <algorithm>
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
    void write(std::ostream& out) const {
        out<<"wardrobe1 "<<unlocked[0]<<" "<<unlocked[1]<<" "<<equipped[0]<<" "<<equipped[1]<<"\n";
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
    std::ifstream in(path);std::string key;Wardrobe next;
    if(!(in>>key) || key!="wardrobe1" || !next.read(in))return false;
    next.inheritUnlocks(state);state=next;return true;
}
inline bool saveProfile(const std::filesystem::path& path,Wardrobe state){
    if(path.empty())return true;
    Wardrobe previous;
    if(loadProfile(path,previous)){
        state.inheritUnlocks(previous);
        // World autosaves run every seven seconds. Unchanged appearance
        // must not generate another profile write or replace the file.
        if(state.same(previous))return true;
    }
    auto pending=path;pending+=".tmp";
    std::ofstream out(pending);if(!out)return false;
    state.write(out);out.close();if(!out)return false;
    std::error_code error;std::filesystem::rename(pending,path,error);return !error;
}
// Fixed-resource exchange: whole blocks only, checked before any mutation.
inline bool exchange(std::int64_t& source,std::int64_t& target,std::int64_t cost,std::int64_t reward,std::int64_t cap){
    if(&source==&target || cost<=0 || reward<=0 || cap<reward || source<cost || target<0 || target>cap-reward)return false;
    source-=cost;target+=reward;return true;
}
}
