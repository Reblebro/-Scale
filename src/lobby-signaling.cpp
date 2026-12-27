#include "lobby-signaling.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace scale::net {
namespace {
#ifdef _WIN32
using SocketHandle=SOCKET;
constexpr SocketHandle BadSocket=INVALID_SOCKET;
void closeHandle(SocketHandle s){closesocket(s);}
#else
using SocketHandle=int;
constexpr SocketHandle BadSocket=-1;
void closeHandle(SocketHandle s){::close(s);}
#endif
uint64_t nowMs(){
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
struct ParsedUrl {
    bool https=false;
    std::string host;
    uint16_t port=0;
    std::string path;
};
bool validUrlChars(std::string_view text){
    if(text.empty()||text.size()>512)return false;
    for(unsigned char c:text){
        if(c<=32||c>126)return false;
        const bool allowed=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
            c==':'||c=='/'||c=='.'||c=='-'||c=='_'||c=='~'||c=='?'||c=='&'||c=='='||c=='%'||c=='+'||c=='#';
        if(!allowed)return false;
    }
    return true;
}
bool parseBrokerUrl(const std::string& base,std::string_view path,ParsedUrl& out){
    if(!validUrlChars(base))return false;
    const std::string full=base+(path.empty()?"":std::string(path));
    if(!validUrlChars(full))return false;
    std::string_view rest;
    if(full.starts_with("https://")){out.https=true;rest=std::string_view(full).substr(8);}
    else if(full.starts_with("http://")){out.https=false;rest=std::string_view(full).substr(7);}
    else return false;
    const auto slash=rest.find('/');
    const auto authority=slash==std::string_view::npos?rest:rest.substr(0,slash);
    out.path=slash==std::string_view::npos?"/":std::string(rest.substr(slash));
    if(authority.empty()||authority.size()>260)return false;
    // Reject userinfo and IPv6 literals; the Worker deployment is a plain host.
    if(authority.find('@')!=std::string_view::npos||authority.find('[')!=std::string_view::npos)return false;
    std::string host;uint16_t port=out.https?443:80;
    const auto colon=authority.rfind(':');
    if(colon!=std::string_view::npos){
        if(authority.find(':')!=colon)return false;
        host=std::string(authority.substr(0,colon));
        const auto digits=authority.substr(colon+1);
        if(digits.empty()||digits.size()>5)return false;
        unsigned value=0;for(char c:digits){if(c<'0'||c>'9')return false;value=value*10+unsigned(c-'0');}
        if(!value||value>65535)return false;
        port=uint16_t(value);
    }else host=std::string(authority);
    if(host.empty())return false;
    for(unsigned char c:host){
        const bool ok=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-';
        if(!ok)return false;
    }
    out.host=host;out.port=port;
    return true;
}
std::string urlEncode(std::string_view text){
    static constexpr char Hex[]="0123456789ABCDEF";
    std::string out;
    for(unsigned char c:text){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')
            out.push_back(char(c));
        else{out.push_back('%');out.push_back(Hex[c>>4]);out.push_back(Hex[c&15]);}
    }
    return out;
}
std::string trim(std::string text){
    while(!text.empty()&&(text.back()=='\r'||text.back()=='\n'||text.back()==' '||text.back()=='\t'))text.pop_back();
    std::size_t begin=0;while(begin<text.size()&&(text[begin]=='\r'||text[begin]=='\n'||text[begin]==' '||text[begin]=='\t'))++begin;
    return text.substr(begin);
}
bool waitReady(SocketHandle s,bool write,unsigned timeoutMs){
    fd_set set;FD_ZERO(&set);FD_SET(s,&set);
    timeval tv{int(timeoutMs/1000),int((timeoutMs%1000)*1000)};
#ifdef _WIN32
    const int rc=select(0,write?nullptr:&set,write?&set:nullptr,nullptr,&tv);
#else
    const int rc=select(int(s)+1,write?nullptr:&set,write?&set:nullptr,nullptr,&tv);
#endif
    return rc>0;
}
SocketHandle connectTcp(const Address& address,unsigned timeoutMs){
#ifdef _WIN32
    WSADATA w{};const bool started=WSAStartup(MAKEWORD(2,2),&w)==0;
#endif
    SocketHandle s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(s==BadSocket){
#ifdef _WIN32
        if(started)WSACleanup();
#endif
        return BadSocket;
    }
    sockaddr_in target{};target.sin_family=AF_INET;target.sin_port=htons(address.port);
    target.sin_addr.s_addr=htonl(address.ip);
    bool ok=true;
#ifdef _WIN32
    u_long nonblock=1;ioctlsocket(s,FIONBIO,&nonblock);
#else
    const int flags=fcntl(s,F_GETFL,0);fcntl(s,F_SETFL,flags|O_NONBLOCK);
#endif
    const int rc=connect(s,reinterpret_cast<const sockaddr*>(&target),sizeof(target));
#ifdef _WIN32
    ok=rc==0||WSAGetLastError()==WSAEWOULDBLOCK;
#else
    ok=rc==0||errno==EINPROGRESS;
#endif
    if(ok&&rc!=0){
        ok=waitReady(s,true,timeoutMs);
        if(ok){
            int error=0;
#ifdef _WIN32
            int length=sizeof(error);
#else
            socklen_t length=sizeof(error);
#endif
            if(getsockopt(s,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&length)!=0||error!=0)ok=false;
        }
    }
#ifdef _WIN32
    if(ok){u_long blocking=0;ioctlsocket(s,FIONBIO,&blocking);}
#else
    if(ok)fcntl(s,F_SETFL,flags);
#endif
    if(!ok){
        closeHandle(s);
        s=BadSocket;
#ifdef _WIN32
        if(started)WSACleanup();
#endif
    }
    return s;
}
std::string httpRaw(const ParsedUrl& url,const std::string& method,std::string_view body,unsigned timeoutMs,std::string& error){
    if(url.https){error="https requires curl transport";return {};}
    Address address{};
    if(url.host=="localhost"){
        if(auto a=parseAddress("127.0.0.1:"+std::to_string(url.port)))address=*a;
    }else if(auto a=parseAddress(url.host+":"+std::to_string(url.port)))address=*a;
    else if(auto a=resolveAddress(url.host,url.port))address=*a;
    if(!address.ip){error="cannot resolve broker host";return {};}
    SocketHandle s=connectTcp(address,timeoutMs);
    if(s==BadSocket){error="broker connection failed";return {};}
    std::string request=method+" "+url.path+" HTTP/1.1\r\nHost: "+url.host+":"+std::to_string(url.port)+
        "\r\nConnection: close\r\nAccept: application/json\r\nUser-Agent: Scale-Lobby/1\r\n";
    if(!body.empty()||method=="POST"){
        request+="Content-Type: application/json\r\nContent-Length: "+std::to_string(body.size())+"\r\n";
    }
    request+="\r\n";
    request.append(body);
    std::string raw;
    const uint64_t deadline=nowMs()+timeoutMs;
    std::size_t sent=0;
    while(sent<request.size()){
        if(nowMs()>deadline||!waitReady(s,true,timeoutMs)){error="broker send timeout";closeHandle(s);return {};}
        const auto n=send(s,request.data()+sent,int(request.size()-sent),0);
        if(n<=0){error="broker send failed";closeHandle(s);return {};}
        sent+=std::size_t(n);
    }
    std::array<char,4096> buffer{};
    while(raw.size()<262144){
        if(nowMs()>deadline){error="broker receive timeout";closeHandle(s);return {};}
        if(!waitReady(s,false,std::min<unsigned>(timeoutMs,250)))continue;
        const auto n=recv(s,buffer.data(),int(buffer.size()),0);
        if(n==0)break;
        if(n<0){
            // A nonblocking recv may report would-block after select timing.
#ifdef _WIN32
            if(WSAGetLastError()==WSAEWOULDBLOCK)continue;
#else
            if(errno==EAGAIN||errno==EWOULDBLOCK)continue;
#endif
            error="broker receive failed";closeHandle(s);return {};
        }
        raw.append(buffer.data(),std::size_t(n));
        const auto split=raw.find("\r\n\r\n");
        if(split!=std::string::npos){
            std::size_t headerEnd=split+4;
            const std::string_view headers(raw.data(),headerEnd);
            const auto cl=headers.find("content-length:");
            if(cl!=std::string_view::npos){
                std::size_t pos=cl+15;while(pos<headers.size()&&(headers[pos]==' '||headers[pos]=='\t'))++pos;
                std::size_t length=0;bool any=false;
                while(pos<headers.size()&&headers[pos]>='0'&&headers[pos]<='9'){length=length*10+std::size_t(headers[pos]-'0');any=true;++pos;}
                if(any&&raw.size()>=headerEnd+length){
                    raw.resize(headerEnd+length);break;
                }
            }
        }
    }
    closeHandle(s);
#ifdef _WIN32
    WSACleanup();
#endif
    const auto split=raw.find("\r\n\r\n");
    if(split==std::string::npos){error="malformed HTTP response";return {};}
    std::string_view headers(raw.data(),split);
    const auto lineEnd=headers.find("\r\n");
    const auto statusLine=headers.substr(0,lineEnd);
    const auto firstSpace=statusLine.find(' ');
    if(firstSpace==std::string_view::npos){error="malformed HTTP status";return {};}
    int status=0;
    for(char c:statusLine.substr(firstSpace+1)){
        if(c<'0'||c>'9')break;
        status=status*10+(c-'0');
    }
    if(status<100||status>599){error="invalid HTTP status";return {};}
    // Check chunked encoding before raw reassignment below.
    const bool isChunked=headers.find("transfer-encoding: chunked")!=std::string_view::npos||
                        headers.find("Transfer-Encoding: chunked")!=std::string_view::npos;
    raw=raw.substr(split+4);
    // Handle chunked responses from reverse proxies if present.
    if(isChunked){
        std::string decoded;std::size_t pos=0;
        while(pos<raw.size()){
            const auto line=raw.find("\r\n",pos);if(line==std::string::npos)break;
            std::size_t size=0;bool any=false;
            for(std::size_t i=pos;i<line;++i){
                const char c=raw[i];if(c==';')break;
                if(c>='0'&&c<='9'){size=size*16+std::size_t(c-'0');any=true;}
                else if(c>='a'&&c<='f'){size=size*16+std::size_t(c-'a'+10);any=true;}
                else if(c>='A'&&c<='F'){size=size*16+std::size_t(c-'A'+10);any=true;}
                else if(c!=' '&&c!='\t')return {};
            }
            if(!any)break;
            pos=line+2;
            if(!size)break;
            if(pos+size>raw.size())break;
            decoded.append(raw,pos,size);pos+=size+2;
        }
        raw=std::move(decoded);
    }
    // Encode status in a synthetic first line? Keep body only; callers need
    // status separately. Prefix with a tiny header stripped by httpRequest.
    std::string out=std::to_string(status)+"\n"+raw;
    (void)lineEnd;
    return out;
}
int systemExitCode(int rc){
#ifdef _WIN32
    return rc;
#else
    if(rc==-1)return -1;
    return WIFEXITED(rc)?WEXITSTATUS(rc):-1;
#endif
}
std::string readBoundedFile(const std::filesystem::path& path,std::size_t limit){
    std::ifstream in(path,std::ios::binary);
    if(!in)return {};
    std::string data;
    char buffer[4096];
    while(in&&data.size()<limit){
        in.read(buffer,sizeof(buffer));
        const auto got=in.gcount();
        if(got<=0)break;
        data.append(buffer,std::size_t(got));
    }
    if(data.size()>limit)data.resize(limit);
    return data;
}
std::string httpCurl(const ParsedUrl& url,const std::string& method,std::string_view body,unsigned timeoutMs,std::string& error){
    static std::atomic<uint64_t> serial{0};
    const auto token=std::to_string(nowMs())+"_"+std::to_string(serial.fetch_add(1));
    std::error_code ec;
    const auto base=std::filesystem::temp_directory_path(ec);
    if(ec){error="temp directory unavailable";return {};}
    const auto requestPath=base/("scale-lobby-"+token+".req");
    const auto responsePath=base/("scale-lobby-"+token+".resp");
    const auto statusPath=base/("scale-lobby-"+token+".status");
    const auto errPath=base/("scale-lobby-"+token+".err");
    struct Cleanup{std::filesystem::path a,b,c,d;~Cleanup(){std::error_code e;std::filesystem::remove(a,e);std::filesystem::remove(b,e);std::filesystem::remove(c,e);std::filesystem::remove(d,e);}} cleanup{requestPath,responsePath,statusPath,errPath};
    if(!body.empty()){
        std::ofstream out(requestPath,std::ios::binary);
        if(!out){error="cannot create request file";return {};}
        out.write(body.data(),std::streamsize(body.size()));
        if(!out){error="cannot write request file";return {};}
    }
    const std::string fullUrl=("https://"+url.host+":"+std::to_string(url.port)+url.path);
    if(!validUrlChars(fullUrl)){error="invalid broker URL";return {};}
    const unsigned seconds=std::max<unsigned>(1u,timeoutMs/1000);
    std::string command="curl --silent --show-error --max-time "+std::to_string(seconds)+
        " --connect-timeout "+std::to_string(std::max<unsigned>(1u,std::min<unsigned>(seconds,2u)));
    command+=" -X "+method+" -H \"Content-Type: application/json\" -H \"Accept: application/json\"";
    if(method=="POST"||!body.empty())command+=" --data-binary @\""+requestPath.string()+"\"";
    command+=" -o \""+responsePath.string()+"\" -w \"%{http_code}\" \""+fullUrl+"\" > \""+statusPath.string()+"\" 2> \""+errPath.string()+"\"";
    const int rc=std::system(command.c_str());
    if(systemExitCode(rc)!=0){
        const auto detail=trim(readBoundedFile(errPath,512));
        error=detail.empty()?"broker HTTPS request failed":detail;
        return {};
    }
    int status=0;
    const auto code=trim(readBoundedFile(statusPath,16));
    for(char c:code){if(c<'0'||c>'9')break;status=status*10+(c-'0');}
    if(status<100||status>599){error="invalid HTTPS status";return {};}
    return std::to_string(status)+"\n"+readBoundedFile(responsePath,262144);
}
std::pair<int,std::string> decodeTransportResult(const std::string& raw){
    const auto nl=raw.find('\n');
    if(nl==std::string::npos)return {0,{}};
    int status=0;
    for(std::size_t i=0;i<nl;++i){const char c=raw[i];if(c<'0'||c>'9')break;status=status*10+(c-'0');}
    return {status,raw.substr(nl+1)};
}
std::optional<std::size_t> skipSpace(std::string_view s,std::size_t pos){
    while(pos<s.size()&&(s[pos]==' '||s[pos]=='\t'||s[pos]=='\r'||s[pos]=='\n'))++pos;
    return pos<=s.size()?std::optional<std::size_t>(pos):std::nullopt;
}
bool parseJsonString(std::string_view s,std::size_t pos,std::string& out,std::size_t* next=nullptr){
    if(pos>=s.size()||s[pos]!='"')return false;
    ++pos;out.clear();
    while(pos<s.size()){
        const char c=s[pos++];
        if(c=='"'){if(next)*next=pos;return true;}
        if(static_cast<unsigned char>(c)<32)return false;
        if(c=='\\'){
            if(pos>=s.size())return false;
            const char esc=s[pos++];
            switch(esc){
            case '"':out.push_back('"');break;case '\\':out.push_back('\\');break;case '/':out.push_back('/');break;
            case 'b':out.push_back('\b');break;case 'f':out.push_back('\f');break;case 'n':out.push_back('\n');break;
            case 'r':out.push_back('\r');break;case 't':out.push_back('\t');break;
            case 'u':{
                if(pos+4>s.size())return false;
                unsigned value=0;
                for(unsigned i=0;i<4;++i){
                    const char h=s[pos++];value<<=4;
                    if(h>='0'&&h<='9')value|=unsigned(h-'0');
                    else if(h>='a'&&h<='f')value|=unsigned(h-'a'+10);
                    else if(h>='A'&&h<='F')value|=unsigned(h-'A'+10);
                    else return false;
                }
                if(value<0x80)out.push_back(char(value));
                else if(value<0x800){out.push_back(char(0xC0|(value>>6)));out.push_back(char(0x80|(value&0x3F)));}
                else{out.push_back(char(0xE0|(value>>12)));out.push_back(char(0x80|((value>>6)&0x3F)));out.push_back(char(0x80|(value&0x3F)));}
                break;}
            default:return false;
            }
        }else out.push_back(c);
    }
    return false;
}
std::optional<std::string> jsonFieldString(std::string_view object,std::string_view key){
    const std::string pattern="\""+std::string(key)+"\"";
    std::size_t pos=0;
    while((pos=object.find(pattern,pos))!=std::string_view::npos){
        auto cursor=skipSpace(object,pos+pattern.size());
        if(!cursor||*cursor>=object.size()||object[*cursor]!=':'){pos+=pattern.size();continue;}
        cursor=skipSpace(object,*cursor+1);
        if(!cursor||*cursor>=object.size())return std::nullopt;
        std::string value;
        if(!parseJsonString(object,*cursor,value))return std::nullopt;
        return value;
    }
    return std::nullopt;
}
std::optional<double> jsonFieldNumber(std::string_view object,std::string_view key){
    const std::string pattern="\""+std::string(key)+"\"";
    const auto pos=object.find(pattern);
    if(pos==std::string_view::npos)return std::nullopt;
    auto cursor=skipSpace(object,pos+pattern.size());
    if(!cursor||*cursor>=object.size()||object[*cursor]!=':')return std::nullopt;
    cursor=skipSpace(object,*cursor+1);
    if(!cursor||*cursor>=object.size())return std::nullopt;
    std::size_t end=*cursor;
    while(end<object.size()&&(std::isdigit(static_cast<unsigned char>(object[end]))||object[end]=='-'||object[end]=='+'||object[end]=='.'||object[end]=='e'||object[end]=='E'))++end;
    if(end==*cursor||end-*cursor>32)return std::nullopt;
    try{
        std::string text(object.substr(*cursor,end-*cursor));
        std::size_t used=0;const double value=std::stod(text,&used);
        if(used!=text.size()||!std::isfinite(value))return std::nullopt;
        return value;
    }catch(...){return std::nullopt;}
}
std::optional<bool> jsonFieldBool(std::string_view object,std::string_view key){
    const std::string pattern="\""+std::string(key)+"\"";
    const auto pos=object.find(pattern);
    if(pos==std::string_view::npos)return std::nullopt;
    auto cursor=skipSpace(object,pos+pattern.size());
    if(!cursor||*cursor>=object.size()||object[*cursor]!=':')return std::nullopt;
    cursor=skipSpace(object,*cursor+1);
    if(!cursor||*cursor>=object.size())return std::nullopt;
    if(object.substr(*cursor,4)=="true")return true;
    if(object.substr(*cursor,5)=="false")return false;
    return std::nullopt;
}
// Extract the balanced JSON value following `"key":` and return its span.
std::optional<std::string_view> jsonFieldValue(std::string_view object,std::string_view key){
    const std::string pattern="\""+std::string(key)+"\"";
    const auto pos=object.find(pattern);
    if(pos==std::string_view::npos)return std::nullopt;
    auto cursor=skipSpace(object,pos+pattern.size());
    if(!cursor||*cursor>=object.size()||object[*cursor]!=':')return std::nullopt;
    cursor=skipSpace(object,*cursor+1);
    if(!cursor||*cursor>=object.size())return std::nullopt;
    const std::size_t start=*cursor;
    if(object[start]=='"'){
        std::string ignore;std::size_t next=0;
        if(!parseJsonString(object,start,ignore,&next))return std::nullopt;
        return object.substr(start,next-start);
    }
    if(object[start]=='['||object[start]=='{'){
        const char open=object[start],close=open=='['?']':'}';
        int depth=0;bool inString=false,escape=false;
        for(std::size_t i=start;i<object.size();++i){
            const char c=object[i];
            if(inString){
                if(escape)escape=false;
                else if(c=='\\')escape=true;
                else if(c=='"')inString=false;
                continue;
            }
            if(c=='"'){inString=true;continue;}
            if(c==open)++depth;
            else if(c==close&&--depth==0)return object.substr(start,i-start+1);
        }
        return std::nullopt;
    }
    std::size_t end=start;
    while(end<object.size()&&object[end]!=','&&object[end]!='}'&&object[end]!=']'&&object[end]!=' '&&object[end]!='\r'&&object[end]!='\n'&&object[end]!='\t')++end;
    return object.substr(start,end-start);
}
std::vector<std::string_view> splitArrayObjects(std::string_view array){
    std::vector<std::string_view> out;
    if(array.size()<2||array.front()!='[')return out;
    std::size_t i=1;
    while(i<array.size()&&out.size()<128){
        while(i<array.size()&&(array[i]==' '||array[i]==','||array[i]=='\r'||array[i]=='\n'||array[i]=='\t'))++i;
        if(i>=array.size()||array[i]==']')break;
        if(array[i]=='"'){
            std::string text;std::size_t next=0;
            if(!parseJsonString(array,i,text,&next))break;
            out.push_back(array.substr(i,next-i));i=next;continue;
        }
        if(array[i]=='{'){
            int depth=0;bool inString=false,escape=false;
            std::size_t start=i;
            for(;i<array.size();++i){
                const char c=array[i];
                if(inString){
                    if(escape)escape=false;
                    else if(c=='\\')escape=true;
                    else if(c=='"')inString=false;
                    continue;
                }
                if(c=='"'){inString=true;continue;}
                if(c=='{')++depth;
                else if(c=='}'&&--depth==0){++i;out.push_back(array.substr(start,i-start));break;}
            }
            if(depth!=0)break;
            continue;
        }
        const auto comma=array.find(',',i);
        if(comma==std::string_view::npos)break;
        i=comma+1;
    }
    return out;
}
std::vector<Address> parseAddressArrayValue(std::string_view array){
    std::vector<Address> out;
    if(array.empty()||array.front()!='[')return out;
    for(const auto item:splitArrayObjects(array)){
        if(item.size()<2||item.front()!='"')continue;
        std::string text;
        if(!parseJsonString(item,0,text))continue;
        if(auto address=parseAddress(text))out.push_back(*address);
        if(out.size()>=16)break;
    }
    return out;
}
std::string serializeAddressArray(const std::vector<Address>& addresses){
    std::string out="[";
    bool first=true;
    for(const auto& address:addresses){
        if(!address.ip||!address.port)continue;
        if(!first)out+=",";
        first=false;
        out+="\""+formatAddress(address)+"\"";
        if(out.size()>512)break;
    }
    out+="]";
    return out;
}
}
std::string jsonEscape(std::string_view text){
    static constexpr char Hex[]="0123456789abcdef";
    std::string out;out.reserve(text.size()+8);
    for(unsigned char c:text){
        switch(c){
        case '"':out+="\\\"";break;
        case '\\':out+="\\\\";break;
        case '\b':out+="\\b";break;
        case '\f':out+="\\f";break;
        case '\n':out+="\\n";break;
        case '\r':out+="\\r";break;
        case '\t':out+="\\t";break;
        default:
            if(c<32||c>126){out+="\\u00";out.push_back(Hex[c>>4]);out.push_back(Hex[c&15]);}
            else out.push_back(char(c));
        }
    }
    return out;
}
std::string serializeLobbyRegistration(const LobbyInfo& info,Address mapped,const std::vector<Address>& candidates){
    std::vector<Address> all;
    if(mapped.ip&&mapped.port)all.push_back(mapped);
    for(auto address:candidates)if(address.ip&&address.port&&std::none_of(all.begin(),all.end(),[&](const Address& a){return a==address;}))all.push_back(address);
    if(all.size()>16)all.resize(16);
    const uint8_t players=std::clamp<uint8_t>(info.player_count,1,4);
    const uint8_t maxPlayers=std::clamp<uint8_t>(info.max_players,players,4);
    std::string out="{";
    out+="\"lobby_id\":\""+jsonEscape(info.lobby_id)+"\",";
    out+="\"lobby_name\":\""+jsonEscape(info.lobby_name)+"\",";
    out+="\"host_name\":\""+jsonEscape(info.host_name)+"\",";
    out+="\"player_count\":"+std::to_string(players)+",";
    out+="\"max_players\":"+std::to_string(maxPlayers)+",";
    out+="\"scale_mode\":\""+jsonEscape(info.scale_mode)+"\",";
    out+="\"version\":\""+jsonEscape(info.version)+"\",";
    out+="\"listed\":"+(info.listed?std::string("true"):std::string("false"))+",";
    out+="\"last_heartbeat\":"+std::to_string(info.last_heartbeat)+",";
    out+="\"address\":\""+jsonEscape(mapped.ip&&mapped.port?formatAddress(mapped):std::string{})+"\",";
    out+="\"candidates\":"+serializeAddressArray(all)+"}";
    return out;
}
std::vector<DiscoveredHost> parseLobbyList(std::string_view json,double pingMs){
    std::vector<DiscoveredHost> out;
    const auto lobbies=jsonFieldValue(json,"lobbies");
    if(!lobbies||lobbies->empty()||lobbies->front()!='[')return out;
    for(const auto object:splitArrayObjects(*lobbies)){
        if(object.size()<2||object.front()!='{')continue;
        DiscoveredHost host{};
        host.lobby_id=jsonFieldString(object,"lobby_id").value_or("");
        host.lobby_name=jsonFieldString(object,"lobby_name").value_or("");
        host.host_name=jsonFieldString(object,"host_name").value_or("");
        host.scale_mode=jsonFieldString(object,"scale_mode").value_or("coop");
        host.version=jsonFieldString(object,"version").value_or("");
        const auto players=jsonFieldNumber(object,"player_count");
        const auto maxPlayers=jsonFieldNumber(object,"max_players");
        host.players=players?uint8_t(std::clamp<int>(int(*players),1,4)):1;
        host.maxPlayers=maxPlayers?uint8_t(std::clamp<int>(int(*maxPlayers),1,4)):4;
        if(host.maxPlayers<host.players)host.maxPlayers=host.players;
        host.listed=jsonFieldBool(object,"listed").value_or(false);
        if(auto listedAddress=jsonFieldString(object,"address")){
            if(auto parsed=parseAddress(*listedAddress))host.address=*parsed;
        }
        if(!host.address.ip){
            if(auto candidates=jsonFieldValue(object,"candidates")){
                auto list=parseAddressArrayValue(*candidates);
                if(!list.empty())host.address=list.front();
            }
        }
        if(!host.address.ip||!host.address.port||host.lobby_id.empty())continue;
        host.pingMs=std::max<double>(0.,pingMs);
        if(out.size()<64)out.push_back(std::move(host));
    }
    return out;
}
std::vector<SignalCandidate> parseGuests(std::string_view json){
    std::vector<SignalCandidate> out;
    const auto guests=jsonFieldValue(json,"guests");
    if(!guests||guests->empty()||guests->front()!='[')return out;
    for(const auto object:splitArrayObjects(*guests)){
        if(object.size()<2||object.front()!='{')continue;
        SignalCandidate candidate;
        candidate.peer_id=jsonFieldString(object,"peer_id").value_or("");
        if(auto candidates=jsonFieldValue(object,"candidates"))
            candidate.addresses=parseAddressArrayValue(*candidates);
        if(candidate.peer_id.empty()||candidate.addresses.empty())continue;
        if(out.size()<32)out.push_back(std::move(candidate));
    }
    return out;
}
std::vector<Address> parseAddressArray(std::string_view json,std::string_view key){
    const auto value=jsonFieldValue(json,key);
    if(!value)return {};
    return parseAddressArrayValue(*value);
}
SignalingClient::SignalingClient(std::string baseUrl,unsigned timeoutMs):timeoutMs_(std::max<unsigned>(250u,std::min<unsigned>(timeoutMs,30000u))){
    setBaseUrl(std::move(baseUrl));
}
void SignalingClient::setBaseUrl(std::string baseUrl){
    while(!baseUrl.empty()&&(baseUrl.back()=='/'||baseUrl.back()==' '))baseUrl.pop_back();
    baseUrl_=std::move(baseUrl);
}
SignalResponse SignalingClient::get(std::string_view path) const{
    SignalResponse result;
    if(baseUrl_.empty()){result.error="signaling broker not configured";return result;}
    ParsedUrl url;
    if(!parseBrokerUrl(baseUrl_,path,url)){result.error="invalid signaling broker URL";return result;}
    std::string error;
    const auto raw=url.https?httpCurl(url,"GET",{},timeoutMs_,error):httpRaw(url,"GET",{},timeoutMs_,error);
    if(!error.empty()){result.error=std::move(error);return result;}
    auto [status,body]=decodeTransportResult(raw);
    result.status=status;result.body=std::move(body);result.ok=true;
    return result;
}
SignalResponse SignalingClient::post(std::string_view path,std::string_view body) const{
    SignalResponse result;
    if(baseUrl_.empty()){result.error="signaling broker not configured";return result;}
    ParsedUrl url;
    if(!parseBrokerUrl(baseUrl_,path,url)){result.error="invalid signaling broker URL";return result;}
    std::string error;
    const auto raw=url.https?httpCurl(url,"POST",body,timeoutMs_,error):httpRaw(url,"POST",body,timeoutMs_,error);
    if(!error.empty()){result.error=std::move(error);return result;}
    auto [status,responseBody]=decodeTransportResult(raw);
    result.status=status;result.body=std::move(responseBody);result.ok=true;
    return result;
}
bool SignalingClient::registerLobby(const LobbyInfo& info,Address mapped,const std::vector<Address>& candidates,
    std::vector<SignalCandidate>* guests,std::string* error) const{
    const auto response=post("/v1/register",serializeLobbyRegistration(info,mapped,candidates));
    if(!response.ok||response.status!=200){
        if(error)*error=response.error.empty()?"broker rejected lobby registration ("+std::to_string(response.status)+")":response.error;
        return false;
    }
    if(guests)*guests=parseGuests(response.body);
    return true;
}
bool SignalingClient::unregisterLobby(std::string_view lobbyId,std::string* error) const{
    const std::string body="{\"lobby_id\":\""+jsonEscape(lobbyId)+"\"}";
    const auto response=post("/v1/unregister",body);
    if(!response.ok||response.status!=200){
        if(error)*error=response.error.empty()?"broker rejected lobby removal":response.error;
        return false;
    }
    return true;
}
std::vector<DiscoveredHost> SignalingClient::listLobbies(std::string_view query,double pingMs,std::string* error) const{
    std::string path="/v1/lobbies";
    if(!query.empty())path+="?q="+urlEncode(query);
    const auto response=get(path);
    if(!response.ok||response.status!=200){
        if(error)*error=response.error.empty()?"broker lobby query failed ("+std::to_string(response.status)+")":response.error;
        return {};
    }
    if(error)error->clear();
    return parseLobbyList(response.body,pingMs);
}
bool SignalingClient::exchangeCandidates(std::string_view lobbyId,bool host,std::string_view peerId,
    const std::vector<Address>& candidates,std::vector<SignalCandidate>* guests,
    std::vector<Address>* hostCandidates,std::string* error) const{
    std::string body="{";
    body+="\"lobby_id\":\""+jsonEscape(lobbyId)+"\",";
    body+="\"role\":\""+(host?std::string("host"):std::string("guest"))+"\",";
    body+="\"peer_id\":\""+jsonEscape(peerId)+"\",";
    body+="\"candidates\":"+serializeAddressArray(candidates)+"}";
    const auto response=post("/v1/candidates",body);
    if(!response.ok||response.status!=200){
        if(error)*error=response.error.empty()?"broker candidate exchange failed ("+std::to_string(response.status)+")":response.error;
        return false;
    }
    if(error)error->clear();
    if(guests)*guests=parseGuests(response.body);
    if(hostCandidates)*hostCandidates=parseAddressArray(response.body,"host");
    return true;
}
}
