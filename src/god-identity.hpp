#pragma once
#include <string_view>

// Official, player-facing creature name. Its quotation marks are part of
// the name, not typography. Keep the historical internal `witness` symbols,
// save keys and mesh identifiers for compatibility with older campaigns.
// Windows filenames cannot contain the literal double-quote character,
// so use this portable file name while preserving the real name in content.
namespace god {
inline constexpr std::string_view OfficialName = "\"god.\"";
inline constexpr std::string_view LegacySaveId = "witness";
static_assert(OfficialName.size()==6);
}
