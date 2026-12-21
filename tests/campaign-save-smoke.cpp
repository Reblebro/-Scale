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
    const auto portable=root/"portable.save",legacy=root/"legacy.save";
    auto legacyBackup=legacy;legacyBackup+=".pre-0.6.0";
    assert(source(root)==Source::Unreadable&&source(portable)==Source::Missing);
    {std::ofstream open(portable,std::ios::binary);open<<"FRONTIER 7\r\nend\r\n";}
    assert(source(portable)==Source::Ready&&preserveLegacyBackup(portable));
    assert(!fs::exists(portable.string()+".pre-0.6.0"));
    {std::ofstream open(legacy);open<<"FRONTIER 6\nend\n";}
    assert(fs::create_directory(legacyBackup)&&!preserveLegacyBackup(legacy));
    assert(fs::is_directory(legacyBackup));
    fs::remove(legacyBackup);
    assert(preserveLegacyBackup(legacy)&&preserveLegacyBackup(legacy));
    std::ifstream original(legacy,std::ios::binary),copy(legacyBackup,std::ios::binary);
    assert(std::string(std::istreambuf_iterator<char>(original),{})==
           std::string(std::istreambuf_iterator<char>(copy),{}));
    std::istringstream huge(std::string(4096,'a'));std::string header;
    assert(!readHeader(huge,header)&&huge.fail());
    std::istringstream embedded(std::string("FRONTIER 7\0\n",12));
    assert(!readHeader(embedded,header));
    std::cout<<"PASS save classification, portable headers, legacy backup, and retained originals\n";
}
