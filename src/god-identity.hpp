#pragma once
#include <string_view>
#include <algorithm>
#include <cmath>

// Official, player-facing creature name. Its quotation marks are part of
// the name, not typography. Keep the historical internal `witness` symbols,
// save keys and mesh identifiers for compatibility with older campaigns.
// Windows filenames cannot contain the literal double-quote character,
// so use this portable file name while preserving the real name in content.
namespace god {
inline constexpr std::string_view OfficialName = "\"god.\"";
inline constexpr std::string_view LegacySaveId = "witness";
static_assert(OfficialName.size()==6);

// Compatibility tokens for older readers, not a live health pool.
// No impact can change identity, presence, or a death/respawn state.
inline constexpr int LegacyAliveHealth = 1800;
inline constexpr int LegacyRespawnSeconds = 0;
inline bool legacyMortalityKey(std::string_view key) noexcept {
    return key=="witnesshealth" || key=="witnesshpv2" || key=="witnessrespawn";
}
inline void reactToImpact(bool present,int amount,double& rage,double& caution) noexcept {
    if(!present || amount<=0)return;
    const auto bounded=[](double value,double increment){
        return std::clamp((std::isfinite(value)?value:0.0)+increment,0.0,1.0);
    };
    rage=bounded(rage,.12);
    caution=bounded(caution,.10);
}
}
