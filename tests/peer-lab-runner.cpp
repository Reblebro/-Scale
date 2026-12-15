#include <filesystem>
#include <string_view>
int runScalePeerLab(const std::filesystem::path&,int);
int main(int argc,char** argv){
 if(argc!=3)return 2;
 const std::string_view role=argv[2];
 if(role!="left"&&role!="right")return 2;
 return runScalePeerLab(argv[1],role=="left"?-1:1);
}
