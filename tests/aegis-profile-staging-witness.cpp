// Independent AEGIS regression: staging must not mutate another file.
#include "../src/player-identity.hpp"
#include <chrono>
#include <iostream>
#include <iterator>
#include <stdexcept>
namespace fs = std::filesystem;
static std::string bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
int main() {
    const auto root = fs::temp_directory_path() / ("scale-aegis-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 3;
    struct Cleanup { fs::path p; ~Cleanup(){std::error_code e; fs::remove_all(p,e);} } cleanup{root};
    const auto path=root/"character.wardrobe", pending=root/"character.wardrobe.tmp";
    const auto unrelated=root/"unrelated.save";
    identity::Wardrobe initial, next;
    if(!identity::saveProfile(path, initial) || !next.unlock(identity::Gloves,1)) return 3;
    const auto original=bytes(path);
    const std::string sentinel="original unrelated player data\n";
    {std::ofstream out(unrelated);out<<sentinel;}
    std::error_code ec;
    fs::create_hard_link(unrelated,pending,ec);
    if(ec){std::cerr<<"BLOCKED: hard-link fixture: "<<ec.message()<<"\n";return 3;}
    const bool saved=identity::saveProfile(path,next);
    const bool unrelatedPreserved=bytes(unrelated)==sentinel;
    identity::Wardrobe loaded;
    const bool committed=identity::loadProfile(path,loaded) && loaded.same(next);
    const bool consistent=saved?committed:bytes(path)==original;
    std::cout<<"saved="<<saved<<" unrelated_preserved="<<unrelatedPreserved
             <<" profile_consistent="<<consistent<<"\n";
    return unrelatedPreserved && consistent ? 0 : 2;
}
