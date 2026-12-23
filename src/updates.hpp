// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "metadata.hpp"
#include <bcrypt.h>
#include <winhttp.h>
#include <thread>

namespace rl::updates {
inline constexpr char version[]="0.4.8";
inline constexpr wchar_t releases[]=L"https://github.com/Ozanaltin/RaidLens/releases";
inline constexpr wchar_t feed[]=L"/Ozanaltin/RaidLens/main/updates/win64.txt";
constexpr size_t archiveLimit=32*1024*1024;
constexpr i64 day=24*60*60*1000LL;
using Numbers=std::array<unsigned,3>;
inline std::optional<Numbers> numbers(string_view s){
    Numbers out{};
    for(size_t n=0;n<out.size();++n){
        auto dot=s.find('.');
        if((n==2)!=(dot==s.npos))return {};
        auto field=s.substr(0,dot);
        if(field.empty()||field.size()>5||(field.size()>1&&field[0]=='0'))return {};
        auto p=std::from_chars(field.data(),field.data()+field.size(),out[n]);
        if(p.ec!=std::errc{} || p.ptr!=field.data()+field.size())return {};
        if(dot!=s.npos)s.remove_prefix(dot+1);
    }
    return out;
}
struct Release {
    string tag,commit,digest;
    bool newer()const{
        auto n=numbers(tag);
        return n&&*n>*numbers(version);
    }
    wstring file()const{return L"RaidLens-"+wide(tag)+L"-win64.zip";}
    wstring path()const{return L"/Ozanaltin/RaidLens/"+wide(commit)+L"/"+file();}
    bool operator==(const Release&)const=default;
};
// Only version, Git object ID and SHA-256. A response cannot supply a URL or filename.
inline std::optional<Release> parse(string_view line){
    if(line.size()>256||!line.starts_with("RL1 "))return {};
    line.remove_prefix(4);
    if(line.ends_with("\n"))line.remove_suffix(1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    auto split=line.find(' ');
    if(split==line.npos||!numbers(line.substr(0,split)))return {};
    auto tag=line.substr(0,split);line.remove_prefix(split+1);
    if(line.size()!=105||line[40]!=' ')return {};
    auto id=line.substr(0,40),hash=line.substr(41);
    auto hex=[](string_view v){return v.find_first_not_of("0123456789abcdef")==v.npos;};
    if(!hex(id)||!hex(hash))return {};
    return Release{string(tag),string(id),string(hash)};
}
inline string digest(string_view data){
    UCHAR hash[32]{};
    if(data.empty()||data.size()>archiveLimit||
       BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,(PUCHAR)data.data(),ULONG(data.size()),hash,32)<0)return {};
    string out;
    constexpr char hex[]="0123456789abcdef";
    for(auto c:hash){out+=hex[c>>4];out+=hex[c&15];}
    return out;
}
struct Internet {
    HINTERNET h;
    explicit Internet(HINTERNET value):h(value){require(h,"Connection failed");}
    Internet(const Internet&)=delete;
    ~Internet(){WinHttpCloseHandle(h);}
};
using Fetch=string(*)(const wstring&,size_t,const std::atomic_bool&);
inline string get(const wstring& path,size_t limit,const std::atomic_bool& cancel){
    if(cancel)return {};
    Internet session(WinHttpOpen(L"RaidLens updater",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    require(WinHttpSetTimeouts(session.h,2500,3000,3000,3500),"Timeout setup failed");
    Internet host(WinHttpConnect(session.h,L"raw.githubusercontent.com",INTERNET_DEFAULT_HTTPS_PORT,0));
    Internet request(WinHttpOpenRequest(host.h,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH));
    DWORD off=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    require(WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&off,sizeof(off)),"Request setup failed");
    require(!cancel&&WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,
                                        WINHTTP_NO_REQUEST_DATA,0,0,0),"Send failed");
    require(!cancel&&WinHttpReceiveResponse(request.h,nullptr),"No response");
    DWORD code=0,size=sizeof(code);
    require(WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                                nullptr,&code,&size,nullptr)&&code==200,"Bad response");
    string body;
    char buffer[16384];
    auto deadline=mono()+(limit>256?60000:7000);
    while(!cancel&&mono()<deadline){
        DWORD count=0;
        require(WinHttpReadData(request.h,buffer,sizeof(buffer),&count),"Read failed");
        if(!count)return body;
        require(count<=limit-body.size(),"Response too large");
        body.append(buffer,count);
    }
    return {};
}
inline fs::path destination(){
    PWSTR dir=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_Downloads,0,nullptr,&dir)))return {};
    fs::path folder(dir);CoTaskMemFree(dir);
    return folder;
}
// Write only a verified ZIP. Never execute a file, overwrite another download, or
// remove a path we did not create. Retain Windows' Internet zone for this file.
inline fs::path saveZip(const fs::path& dir,const Release& rel,const string& bytes,const std::atomic_bool& cancel){
    if(cancel||!dir.is_absolute()||!rel.newer()||!bytes.starts_with("PK\x03\x04")||
       bytes.size()>archiveLimit||rel.digest.size()!=64||digest(bytes)!=rel.digest)return {};
    auto file=dir/rel.file();
    auto part=file.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".part";
    HANDLE h=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return {};
    DWORD wrote=0;
    bool ok=WriteFile(h,bytes.data(),DWORD(bytes.size()),&wrote,nullptr)&&wrote==bytes.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    if(ok){
        auto zone=part+L":Zone.Identifier";
        h=CreateFileW(zone.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        ok=h!=INVALID_HANDLE_VALUE;
        if(ok){
            constexpr char mark[]="[ZoneTransfer]\r\nZoneId=3\r\n";
            ok=WriteFile(h,mark,sizeof(mark)-1,&wrote,nullptr)&&wrote==sizeof(mark)-1;
            CloseHandle(h);
        }
    }
    if(ok&&!cancel&&MoveFileExW(part.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH))return file;
    DeleteFileW(part.c_str());
    return {};
}

enum class Status {Idle,Checking,Current,Available,Failed,Downloading,DownloadFailed,Ready};
struct Updater {
    Status status=Status::Idle;
    Fetch fetch=get;
    fs::path (*downloads)()=destination;
    std::optional<Release> offer;
    fs::path saved;
    i64 last=0,next=0;
    bool error=false;
    bool busy()const{return status==Status::Checking||status==Status::Downloading;}
    bool due(i64 now,i64 wall)const{
        return !busy() && now>=next && (last<=0||last>wall||wall-last>=day);
    }
    bool available()const{return offer&&offer->newer();}
    wstring label()const{
        switch(status){
        case Status::Checking:return L"Checking GitHub...";
        case Status::Current:return L"Up to date   /   Releases \u2197";
        case Status::Failed:return L"Check failed   /   Releases \u2197";
        case Status::Downloading:return L"Downloading and checking ZIP...";
        case Status::DownloadFailed:return L"Retry download   /   "+wide(offer->tag);
        case Status::Available:return L"Download v"+wide(offer->tag)+L"   /   Windows ZIP";
        case Status::Ready:return L"Open Downloads   /   ZIP saved";
        default:return L"View releases on GitHub \u2197";
        }
    }
    void init(const wstring& file,i64 now){
        next=now+60000;
        if(file.empty())return;
        cache=(fs::path(file).parent_path()/L"updates.ini").wstring();
        wchar_t stamp[32]{},value[258]{};
        GetPrivateProfileStringW(L"Updates",L"Checked",L"",stamp,32,cache.c_str());
        wchar_t* end=nullptr;last=std::wcstoll(stamp,&end,10);
        if(!end||*end||last<=0){last=0;return;}
        GetPrivateProfileStringW(L"Updates",L"Latest",L"",value,258,cache.c_str());
        auto info=parse(utf8(value));
        if(!info){last=0;return;}
        if(info->newer()){offer=info;status=Status::Available;}
        else if(info->tag==version)status=Status::Current;
        else last=0;
    }
    // State transitions belong to the dock thread. The worker publishes one result.
    bool start(bool download=false){
        if(busy()||thread.joinable()||(download&&!available()))return false;
        cancel=false;done=false;result={};
        auto expected=download?offer:std::optional<Release>{};
        status=download?Status::Downloading:Status::Checking;
        try{
            thread=std::thread([this,expected]{
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                try{
                    auto info=parse(fetch(feed,256,cancel));
                    result.latest=info;
                    // Do not trust a cached digest or silently change the version requested.
                    if(!cancel && expected && info==expected && info->newer()){
                        auto data=fetch(info->path(),archiveLimit,cancel);
                        if(!cancel)result.file=saveZip(downloads(),*info,data,cancel);
                    }
                }catch(...){}
                done=true;
            });
        }catch(...){status=download?Status::DownloadFailed:Status::Failed;return false;}
        return true;
    }
    void interrupt(){if(busy()&&!done)cancel=true;}
    bool poll(i64 now,i64 wall){
        if(!busy()||!done)return false;
        thread.join();
        const bool download=status==Status::Downloading;
        next=now+60000;
        if(cancel&&result.file.empty()){
            status=available()?Status::Available:Status::Idle;return true;
        }
        if(!result.latest){
            status=download?Status::DownloadFailed:Status::Failed;
            next=now+3600000;return true;
        }
        auto& rel=*result.latest;
        last=wall;
        if(!cache.empty()){
            std::error_code ec;
            fs::create_directories(fs::path(cache).parent_path(),ec);
            auto line=wide("RL1 "+rel.tag+" "+rel.commit+" "+rel.digest);
            error=ec||!WritePrivateProfileStringW(L"Updates",L"Latest",line.c_str(),cache.c_str())||
                !WritePrivateProfileStringW(L"Updates",L"Checked",std::to_wstring(last).c_str(),cache.c_str());
        }
        if(!rel.newer()){
            offer.reset();saved.clear();status=Status::Current;
        }else{
            bool same=offer==result.latest;
            if(!same)saved.clear();
            offer=rel;
            if(!result.file.empty())saved=result.file;
            status=!saved.empty()?Status::Ready:download&&same?Status::DownloadFailed:Status::Available;
        }
        return true;
    }
    void shutdown(){
        cancel=true;
        if(thread.joinable())thread.join();
        status=Status::Idle;
    }
    ~Updater(){shutdown();}
private:
    struct Result {std::optional<Release> latest;fs::path file;} result;
    std::atomic_bool done{false},cancel{false};
    std::thread thread;
    wstring cache;
};
} // namespace rl::updates
