// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "metadata.hpp"
#include <thread>
#include <condition_variable>
#include <deque>
namespace rl {
inline bool local(const wstring& p){
    return p.size()>=3 && ((p[0]>=L'A'&&p[0]<=L'Z')||(p[0]>=L'a'&&p[0]<=L'z')) &&
        p[1]==L':' && (p[2]==L'\\'||p[2]==L'/') &&
        p.find_first_of(L"\r\n:*?\"<>|",2)==wstring::npos;
}
inline wstring retailFolder(wstring path){
    if(!local(path))return {};
    fs::path p(path);
    p=p.lexically_normal();
    if(p.filename().empty())p=p.parent_path();
    if(_wcsicmp(p.filename().c_str(),L"warcraft-live"))p/=L"warcraft-live";
    return p.wstring();
}
inline wstring logFolder(){
    wchar_t dir[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,0,dir)))return {};
    return join(dir,L"Archon App\\logs");
}
inline wstring discover(const wstring& dir){
    // Only inspect recent video output settings. No browser databases or drive searches.
    std::vector<fs::path> logs;
    if(dir.empty()||!fs::is_directory(dir))return {};
    for(auto &f:fs::directory_iterator(dir)){
        auto name=f.path().filename().wstring();
        if(name.starts_with(L"archon-app-") && name.ends_with(L".log") && f.is_regular_file())
            logs.push_back(f.path());
    }
    std::sort(logs.rbegin(),logs.rend());
    if(logs.size()>16)logs.resize(16);
    for(auto &file:logs){
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if(!in)continue;
        auto count=std::min<std::streamoff>(in.tellg(),1024*1024);
        if(count<=0)continue;
        in.seekg(-count,std::ios::end);
        string data(size_t(count),'\0');in.read(data.data(),count);data.resize(in.gcount());
        size_t end=data.size();
        while(end){
            auto pos=data.rfind('\n',end-1);
            auto line=string_view(data).substr(pos+1,end-(pos+1));
            end=pos==string::npos?0:pos;
            if(line.size()>32768 || line.find("[Video]")==line.npos ||
               (line.find("\"outputDirectoryPath\"")==line.npos && line.find("\"videoOutputDirectoryPath\"")==line.npos))continue;
            auto start=line.find('{');if(start==line.npos)continue;
            DataRef obj{api.json(string(line.substr(start)).c_str())};
            if(!obj.ptr)continue;
            auto path=obj.get("videoOutputDirectoryPath");
            if(path.empty()){
                auto game=obj.get("gameVersionId");
                if(game.empty())game=obj.get("userGameVersionId");
                if(game!="warcraft-live")continue;
                path=obj.get("outputDirectoryPath");
            }else if(!path.ends_with("warcraft-live") && !path.ends_with("warcraft-live\\"))continue;
            auto candidate=retailFolder(wide(path));
            // A disconnected or changed newest destination must not silently use an older one.
            if(candidate.empty() || GetDriveTypeW(candidate.substr(0,3).c_str())==DRIVE_REMOTE ||
               !fs::is_directory(fs::path(candidate).parent_path()) ||
               (fs::exists(candidate)&&!fs::is_directory(candidate)))return {};
            return candidate;
        }
    }
    return {};
}
struct Job {
    bool archon=false;
    wstring dir,source;
    Event pull{};
    Video video;
    i64 started=0;
    // Only automatic Archon jobs that began during discovery can resolve later.
    bool pendingFolder=false;
};
inline void resolvePending(Job& j,const wstring& logs){
    if(!j.archon || !j.pendingFolder || !j.dir.empty())return;
    j.dir=discover(logs);
    require(!j.dir.empty(),"Archon folder unavailable - OBS original kept");
}
inline bool isMovie(const fs::path &file){
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    if(!in)return false;
    auto end=uint64_t(in.tellg());
    bool movie=false,media=false;
    auto read=[&](int n){uint64_t v=0;while(n-->0)v=v*256+uint8_t(in.get());return v;};
    for(uint64_t i=0;i+8<=end;){
        in.seekg(i);
        auto size=read(4),tag=read(4);int header=8;
        if(size==1){size=read(8);header=16;}
        else if(!size)size=end-i;
        if(!in || size<uint64_t(header) || size>end-i)return false;
        if(tag==0x6d6f6f76 && size>100)movie=true; // moov
        if(tag==0x6d646174 && size>uint64_t(header))media=true; // mdat
        i+=size;
    }
    return movie&&media;
}
inline bool proceed(void *data,float){return !static_cast<std::atomic_bool*>(data)->load();}
inline DWORD CALLBACK copying(LARGE_INTEGER,LARGE_INTEGER,LARGE_INTEGER,LARGE_INTEGER,DWORD,DWORD,HANDLE,HANDLE,LPVOID data){
    return proceed(data,0)?PROGRESS_CONTINUE:PROGRESS_CANCEL;
}
// The history converter supplies its own cooperative pause and verification
// callbacks. Automatic recording retains the original, independent path.
using StageCheck=void(*)(const fs::path&,const Job&);
inline void publish(const Job& j,std::atomic_bool &cancel,Progress progress=nullptr,
                    void* context=nullptr,StageCheck verify=nullptr){
    require(local(j.dir) && fs::is_directory(j.archon?fs::path(j.dir).parent_path():fs::path(j.dir)),"Folder unavailable");
    require(local(j.source) && fs::is_regular_file(j.source) && fs::file_size(j.source)>0,"OBS file unavailable");
    fs::path root(j.dir),src(j.source);
    auto ext=src.extension().wstring();
    for(auto &c:ext)c=towlower(c);
    require(ext==L".mkv"||ext==L".mp4"||ext==L".mov"||ext==L".flv"||ext==L".ts","Unsupported recording format");
    if(!j.archon && fs::equivalent(root,src.parent_path()))return;
    Replay info;
    if(j.archon){
        require(_wcsicmp(root.filename().c_str(),L"warcraft-live")==0,"Choose the Retail folder");
        require(j.pull.endTime>0,"Missing encounter result");
        info=describe(j.pull,j.video,j.started,readRoster(j.pull));
        if(!fs::exists(root))fs::create_directory(root);
        require(fs::is_directory(root),"Missing Retail directory");
    }
    auto target=root/(j.archon?fs::path(info.stem):src.filename());
    require(!fs::exists(target),"Already exists - skipped");
    auto stage=(j.archon?root.parent_path():root)/(L".raidlens-"+wide(uuid()));
    require(CreateDirectoryW(stage.c_str(),nullptr)!=0,"Cannot stage replay");
    auto out=stage/(j.archon?fs::path(info.stem+L".mp4"):src.filename());
    auto meta=stage/L"metadata.json";
    try{
        require(!cancel,"Export cancelled");
        if(!j.archon){
            require(CopyFileExW(src.c_str(),out.c_str(),copying,&cancel,nullptr,COPY_FILE_FAIL_IF_EXISTS)!=0,
                    "Copy failed - check space");
            require(fs::file_size(src)==fs::file_size(out),"Incomplete copy");
        }else{
            void *task=nullptr;
            require(api.make(&task,utf8(j.source).c_str(),utf8(out.wstring()).c_str()),"OBS cannot open video");
            bool ok=api.remux(task,progress?progress:proceed,progress?context:&cancel);
            api.destroy(task);
            require(ok && isMovie(out),"MP4 remux failed");
            std::ofstream m(meta,std::ios::binary);
            m<<info.json;m.close();require(bool(m),"Metadata write failed");
            if(verify)verify(stage,j);
        }
        if(progress)require(progress(context,100.f),"Export cancelled");
        require(!cancel,"Export cancelled");
        // Rename only after completion. MoveFileW never replaces an existing item.
        require(MoveFileW(j.archon?stage.c_str():out.c_str(),target.c_str())!=0,"Publish failed - original kept");
    }catch(...){
        DeleteFileW(out.c_str());if(j.archon)DeleteFileW(meta.c_str());RemoveDirectoryW(stage.c_str());throw;
    }
    if(!j.archon)RemoveDirectoryW(stage.c_str());
}
struct Exporter {
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Job> jobs;
    std::atomic_bool quit{false};
    std::thread thread;
    wstring message;
    std::optional<wstring> detected;
    bool scan=false;
    ~Exporter(){shutdown();}
    void shutdown(){
        quit=true;
        {std::lock_guard guard(lock);jobs.clear();}
        wake.notify_all();
        if(thread.joinable())thread.join();
    }
    void submit(std::optional<Job> job={}){
        std::lock_guard guard(lock);
        if(quit)return;
        if(!thread.joinable())thread=std::thread([this]{run();});
        if(!job)scan=true;
        else if(jobs.size()<12)jobs.push_back(std::move(*job));
        else message=L"Queue full - OBS original kept";
        wake.notify_one();
    }
    void run(){
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        while(!quit){
            std::unique_lock guard(lock);
            wake.wait(guard,[&]{return quit || scan || !jobs.empty();});
            if(quit)return;
            if(scan){
                scan=false;guard.unlock();
                wstring path;
                try{path=discover(logFolder());}catch(...){}
                guard.lock();detected=std::move(path);continue;
            }
            auto j=std::move(jobs.front());jobs.pop_front();
            message=j.archon?L"Preparing Archon replay...":L"Copying recording...";
            guard.unlock();
            wstring result;
            try{
                if(j.pendingFolder&&j.dir.empty())resolvePending(j,logFolder());
                publish(j,quit);
                result=j.archon?(j.pull.exitedKey?L"Key exit saved - refresh Archon":L"Replay ready - refresh Archon"):L"Saved to custom folder";
            }
            catch(const fs::filesystem_error&){result=L"Disk error - OBS original kept";}
            catch(const std::exception& ex){result=wide(ex.what());}
            catch(...){result=L"Export failed - OBS original kept";}
            if(api.log)api.log(300,"[RaidLens] Export %s, start %lld, end %lld: %s",
                j.archon?"Archon":"custom",(long long)j.pull.stamp,(long long)j.pull.endTime,utf8(result).c_str());
            guard.lock();message=std::move(result);
        }
    }
};
} // namespace rl
