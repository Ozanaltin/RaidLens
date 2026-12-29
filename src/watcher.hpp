// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shlobj.h>
#include <process.h>
#include <atomic>
#include <mutex>
#include <utility>
#include "engine.hpp"
namespace rl {
using std::wstring;
inline i64 mono(){return GetTickCount64();}
inline i64 utc(){FILETIME f;GetSystemTimeAsFileTime(&f);return ((i64(f.dwHighDateTime)<<32)|f.dwLowDateTime)/10000-11644473600000LL;}
inline wstring wide(const string &s){
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
    wstring result(n,L' '); if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),result.data(),n);
    return result;
}
inline wstring join(const wstring &a,const wstring &b){
    return a.empty()?b:a+(a.back()==L'\\'?L"":L"\\")+b;
}
inline wstring settingsPath(){
    wchar_t dir[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,dir)))return {};
    return join(dir,L"obs-studio\\plugin_config\\raidlens\\settings.ini");
}
inline wstring defaultLogs(){
    wchar_t root[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_PROGRAM_FILESX86,nullptr,0,root)))
        return L"C:\\Program Files (x86)\\World of Warcraft\\_retail_\\Logs";
    return join(root,L"World of Warcraft\\_retail_\\Logs");
}
struct Settings {
    wstring file=settingsPath(), folder=defaultLogs();
    bool daily=true,saved=true,archon=false,automatic=true,liveTimer=true;
    wstring customDir,archonDir;
    const wstring &destination()const{return archon?archonDir:customDir;}
    void load(Rules &r){
        if(file.empty())return;
        auto get=[&](const wchar_t *key,int def){return int(GetPrivateProfileIntW(L"RaidLens",key,def,file.c_str()));};
        r.enabled=get(L"Enabled",0)==1;r.preview=get(L"Preview",1)!=0;r.mask=get(L"Raids",8);
        r.keys=get(L"Keys",0)==1;r.minimum=get(L"Min",20);r.grace=get(L"Tail",5);r.normalize();
        daily=get(L"DailyUpdates",1)==1;
        liveTimer=get(L"LiveTimer",1)==1;
        archon=get(L"UseArchon",0)==1;automatic=get(L"AutoDetect",1)==1;
        std::vector<wchar_t> dir(32768);
        if(GetPrivateProfileStringW(L"RaidLens",L"CustomDir",L"",dir.data(),(DWORD)dir.size(),file.c_str()))customDir=dir.data();
        if(GetPrivateProfileStringW(L"RaidLens",L"ArchonDir",L"",dir.data(),(DWORD)dir.size(),file.c_str()))archonDir=dir.data();
        if(GetPrivateProfileStringW(L"RaidLens",L"Logs",L"",dir.data(),(DWORD)dir.size(),file.c_str()))folder=dir.data();
    }
    bool save(const Rules &r){
        if(file.empty())return saved=false;
        auto parent=file.substr(0,file.find_last_of(L"\\"));
        SHCreateDirectoryExW(nullptr,parent.c_str(),nullptr);
        wstring temp=file+L".tmp";
        wstring text=L"\xFEFF[RaidLens]\r\n";
        auto add=[&](const wchar_t *k,int v){text+=wstring(k)+L"="+std::to_wstring(v)+L"\r\n";};
        add(L"DailyUpdates",daily);add(L"LiveTimer",liveTimer);add(L"Enabled",r.enabled);add(L"Preview",r.preview);add(L"Raids",r.mask);add(L"Keys",r.keys);
        add(L"Min",r.minimum);add(L"UseArchon",archon);add(L"AutoDetect",automatic);add(L"Tail",r.grace);
        text+=L"CustomDir="+customDir+L"\r\nArchonDir="+archonDir+L"\r\n";
        text+=L"Logs="+folder+L"\r\n";
        HANDLE h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)return saved=false;
        DWORD bytes=(DWORD)(text.size()*sizeof(wchar_t)),written=0;
        bool ok=WriteFile(h,text.data(),bytes,&written,nullptr) && written==bytes;
        CloseHandle(h);
        return saved=ok && MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
};

enum class FileState {Off,Missing,Waiting,Reading,Error};
struct Tail {
    HANDLE file=INVALID_HANDLE_VALUE;
    wstring path;
    FILETIME created{};
    i64 offset=0;
    bool initial=true;
    Decoder decoder;
    ~Tail(){close();}
    void close(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);file=INVALID_HANDLE_VALUE;}
    template<class Push> FileState scan(const wstring &dir,Push push){
        WIN32_FIND_DATAW row{};
        auto it=FindFirstFileExW(join(dir,L"WoWCombatLog-*.txt").c_str(),FindExInfoBasic,&row,FindExSearchNameMatch,nullptr,0);
        if(it==INVALID_HANDLE_VALUE){
            auto err=GetLastError();
            if(file!=INVALID_HANDLE_VALUE){close();push(Event{Kind::Reset});}
            initial=false;
            return err==ERROR_FILE_NOT_FOUND?FileState::Waiting:FileState::Missing;
        }
        wstring candidate;FILETIME born{};
        do{
            if(row.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
            int cmp=CompareFileTime(&row.ftCreationTime,&born);
            if(cmp>0 || (cmp==0 && candidate<row.cFileName)){candidate=row.cFileName;born=row.ftCreationTime;}
        }while(FindNextFileW(it,&row));
        FindClose(it);
        if(candidate.empty())return FileState::Waiting;
        wstring full=join(dir,candidate);
        if(file!=INVALID_HANDLE_VALUE && full==path && !CompareFileTime(&created,&born))return FileState::Reading;
        HANDLE next=CreateFileW(full.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                               nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(next==INVALID_HANDLE_VALUE)return FileState::Error;
        if(!path.empty())push(Event{Kind::Reset});
        close();file=next;path=full;created=born;decoder={};offset=0;
        if(initial){
            LARGE_INTEGER end{};
            if(!SetFilePointerEx(file,{},&end,FILE_END)){close();return FileState::Error;}
            offset=end.QuadPart;
        }
        initial=false;
        return FileState::Reading;
    }
    template<class Push> int read(Push push,std::vector<char> &block){
        if(file==INVALID_HANDLE_VALUE)return 0;
        LARGE_INTEGER length{};
        if(!GetFileSizeEx(file,&length)){close();return -1;}
        if(length.QuadPart<offset){
            if(!SetFilePointerEx(file,{},nullptr,FILE_BEGIN)){close();return -1;}
            offset=0;decoder={};push(Event{Kind::Reset});
        }
        if(length.QuadPart==offset)return 0;
        DWORD n=0;
        if(!ReadFile(file,block.data(),(DWORD)block.size(),&n,nullptr)){close();return -1;}
        offset+=n;
        // A start row may straddle two reads. Reopen only this region for metadata.
        const i64 from=offset-n-i64(decoder.part.size());
        decoder.feed(string_view(block.data(),n),[&](Event e){
            if(e.kind==Kind::Raid || e.kind==Kind::Key){e.logPath=path;e.logOffset=from;}
            push(e);
        });
        return int(n);
    }
};

// Disk work never runs in an OBS audio/video callback or the Qt main loop.
class Watcher {
    HANDLE halt=nullptr,thread=nullptr;
    std::mutex lock;
    std::vector<Event> queue;
    wstring folder;
    static unsigned __stdcall entry(void *p){
        auto &w=*static_cast<Watcher*>(p);
        try{w.run();}catch(...){w.status=FileState::Error;}
        return 0;
    }
    void run(){
        Tail tail;std::vector<char> buf(256*1024);i64 next=0;
        LiveEventFilter filter;
        auto push=[&](const Event &e){
            const auto wall=utc();
            if(e.stamp<wall-30000 && (e.kind==Kind::Raid || e.kind==Kind::Key))return;
            if(!filter.allow(e,wall))return;
            std::lock_guard<std::mutex> guard(lock);
            // Optional timer events must never crowd out recording boundaries.
            if(e.kind==Kind::Death && queue.size()>=64)return;
            if(queue.size()>=128){queue.clear();queue.push_back(Event{Kind::Reset});}
            queue.push_back(e);
        };
        while(WaitForSingleObject(halt,0)!=WAIT_OBJECT_0){
            if(mono()>=next){status=tail.scan(folder,push);next=mono()+1000;}
            int n=tail.read(push,buf);
            if(n>0)last=mono();
            if(n<0)status=FileState::Error;
            if(n<int(buf.size()) && WaitForSingleObject(halt,125)==WAIT_OBJECT_0)break;
        }
    }
public:
    std::atomic<FileState> status{FileState::Off};
    std::atomic<i64> last{0};
    ~Watcher(){stop();}
    void start(const wstring &dir){
        stop();last=mono();folder=dir;
        halt=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(halt)thread=(HANDLE)_beginthreadex(nullptr,0,entry,this,0,nullptr);
        if(!thread)status=FileState::Error;
        else SetThreadPriority(thread,THREAD_PRIORITY_BELOW_NORMAL);
    }
    void stop(){
        if(halt)SetEvent(halt);
        if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
        if(halt){CloseHandle(halt);halt=nullptr;}
        queue.clear();status=FileState::Off;
    }
    std::vector<Event> drain(){
        std::lock_guard<std::mutex> guard(lock);
        std::vector<Event> events;events.swap(queue);return events;
    }
};
} // namespace rl
