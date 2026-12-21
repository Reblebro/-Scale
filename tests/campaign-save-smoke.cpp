#include "../src/campaign-save.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <sstream>
#include <iostream>
int main(){
    namespace fs=std::filesystem;
    using namespace campaign_save;
    assert(validPosition({-2048,4,-2048})&&!validPosition({2048,4,2048}));
    assert(!validPosition({0,std::numeric_limits<double>::infinity(),0}));
    assert(acceptedHeader("FRONTIER 7")&&acceptedHeader("FRONTIER 7\r"));
    assert(!acceptedHeader("FRONTIER 8")&&!acceptedHeader("FRONTIER 7 trailing"));
    assert(inventoryUnits(1000000LL*FullBlock)==999999LL*FullBlock);
    assert(inventoryUnits(FullBlock/2)==FullBlock/2);
    std::istringstream whitespace{" \n\t"},unsafe{"\nfuture_record 1\n"};
    assert(atEnd(whitespace)&&!atEnd(unsafe));
    const auto root=fs::temp_directory_path()/("campaign-save-smoke-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(root));
    struct Remove {fs::path path;~Remove(){std::error_code error;fs::remove_all(path,error);}} cleanup{root};
    const auto old=root/"world.save",stage=root/"world.save.tmp";
    {std::ofstream out(old);out<<"original";}
    assert(commit(stage,old)==Commit::Failed);
    {std::ifstream in(old);std::string s;in>>s;assert(s=="original");}
    {std::ofstream out(stage);out<<"replacement";}
    assert(!regularWithinLimit(stage,5)&&regularWithinLimit(stage));
    assert(commit(stage,old)==Commit::Replaced);
    assert(!fs::exists(stage));
    {std::ifstream in(old);std::string s;in>>s;assert(s=="replacement");}
    std::cout<<"PASS campaign save boundaries, checked commit, and original retained after staging failure\n";
}
