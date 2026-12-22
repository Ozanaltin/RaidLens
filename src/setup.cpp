// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <array>
#include <vector>
#include <stdexcept>
#include <algorithm>
namespace fs=std::filesystem;
using namespace std;

// The executable carries the two published payloads. No download, script host,
// elevation, or separately extracted DLL is needed.
asm(".section .rdata,\"dr\"\n.global rl_dll,rl_dll_end,rl_locale,rl_locale_end\n"
    "rl_dll:\n.incbin \"build/raidlens.dll\"\nrl_dll_end:\n"
    "rl_locale:\n.incbin \"data/locale/en-US.ini\"\nrl_locale_end:\n.text\n");
extern "C" const char rl_dll[],rl_dll_end[],rl_locale[],rl_locale_end[];
using Bytes=string_view;
static const Bytes dll(rl_dll,uintptr_t(rl_dll_end)-uintptr_t(rl_dll));
static const Bytes localeData(rl_locale,uintptr_t(rl_locale_end)-uintptr_t(rl_locale));
static const array<fs::path,3> names{L"raidlens.dll",L"en-US.ini",L"settings.ini"};
using Targets=array<fs::path,3>;
void require(bool ok,const char* message){if(!ok)throw runtime_error(message);}
void ensureClosed(){
    HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    require(h!=INVALID_HANDLE_VALUE,"Could not check whether OBS is open.");
    PROCESSENTRY32W e{};e.dwSize=sizeof e;
    bool open=false,read=Process32FirstW(h,&e);
    if(read)do{if(!_wcsicmp(e.szExeFile,L"obs64.exe")){open=true;break;}}while(Process32NextW(h,&e));
    CloseHandle(h);
    require(read,"Unable to read process list.");
    require(!open,"Exit OBS fully, including its tray icon, and try again. No running process was stopped.");
}
fs::path envPath(const wchar_t* key){
    wchar_t v[32768];auto n=GetEnvironmentVariableW(key,v,size(v));
    require(n&&n<size(v)&&fs::path(v).is_absolute(),"Missing Windows profile path.");
    return fs::path(v)/L"obs-studio";
}
string readFile(const fs::path& p){
    auto size=fs::file_size(p);require(size<128*1024*1024,"Unexpected size of existing file.");
    ifstream f(p,ios::binary);string s(size,0);
    require(bool(f.read(s.data(),s.size())),"Could not read file.");return s;
}
void writeFile(const fs::path& p,Bytes b){
    fs::create_directories(p.parent_path());
    auto temp=p;temp+=L"."+to_wstring(GetCurrentProcessId())+L".tmp";
    auto h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(h!=INVALID_HANDLE_VALUE,"Cannot stage files. Check permissions on the RaidLens folder.");
    DWORD count=0;
    bool ok=WriteFile(h,b.data(),DWORD(b.size()),&count,nullptr)&&count==b.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    try{
        require(ok&&readFile(temp)==b,"File verification failed.");
        require(MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),
            "Cannot replace file. Check write access and make sure OBS is closed.");
    }catch(...){DeleteFileW(temp.c_str());throw;}
}
void restore(const fs::path& backup,const Targets& dest,size_t count){
    while(count){
        auto i=--count;auto from=backup/names[i];
        if(fs::is_regular_file(from))writeFile(dest[i],readFile(from));
        else if(fs::is_regular_file(from.wstring()+L".absent"))fs::remove(dest[i]);
        else throw runtime_error("Incomplete backup. Check the backup folder.");
    }
}
void rollback(const fs::path& base,const Targets& dest){
    fs::path last;
    if(fs::is_directory(base))for(auto &e:fs::directory_iterator(base)){
        if(e.path().filename().wstring().starts_with(L"rl047-")&&e.is_directory()&&
             fs::is_regular_file(e.path()/L"installed")&&last<e.path())last=e.path();
    }
    require(!last.empty(),"No current 0.4.7 backup for this Windows user.");
    require(readFile(dest[0])==dll,"The installed DLL is different. Refusing to downgrade another build.");
    for(auto& n:names)require(fs::is_regular_file(last/n)||fs::is_regular_file((last/n).wstring()+L".absent"),"Incomplete backup.");
    ensureClosed();
    restore(last,dest,3);fs::rename(last/L"installed",last/L"restored");
    cout<<"Previous version and settings restored. Scene items and history were left in place.\n";
}
void install(const fs::path& base,const Targets& dest,bool heroic){
    FILETIME ft;GetSystemTimeAsFileTime(&ft);
    auto folder=base/(L"rl047-"+to_wstring((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime));
    require(fs::create_directories(folder),"Could not create a unique backup.");
    for(size_t i=0;i<3;i++){
        auto file=folder/names[i];
        if(fs::exists(dest[i])) writeFile(file,readFile(dest[i]));
        else writeFile(file.wstring()+L".absent","absent");
    }
    wcout<<L"Backup saved in "<<folder.wstring()<<L"\n";
    auto ini=folder/L"heroic.ini";
    if(heroic){
        if(fs::is_regular_file(folder/names[2]))writeFile(ini,readFile(folder/names[2]));
        else writeFile(ini,Bytes("\xff\xfe",2));
        for(auto key:{L"Enabled",L"Preview",L"Raids",L"Keys",L"LiveTimer"}){
            wstring k=key;
            int v=k==L"Raids"?4:(k==L"Enabled"||k==L"LiveTimer"?1:0);
            require(WritePrivateProfileStringW(L"RaidLens",key,to_wstring(v).c_str(),ini.c_str())&&
                int(GetPrivateProfileIntW(L"RaidLens",key,99,ini.c_str()))==v,"Could not prepare Heroic settings.");
        }
    }
    ensureClosed();
    size_t count=0;
    try{
        writeFile(dest[0],dll);++count;
        if(readFile(dest[0])!=dll)throw runtime_error("Installed DLL verification failed.");
        writeFile(dest[1],localeData);++count;
        if(heroic){writeFile(dest[2],readFile(ini));++count;}
        writeFile(folder/L"installed","RaidLens 0.4.7");
    }catch(...){restore(folder,dest,count);throw;}
    cout<<"RaidLens 0.4.7 installed and verified.\n";
    if(heroic)cout<<"Heroic only. Automatic recording and timer on. Preview and Mythic+ off.\n";
    cout<<"Open OBS and check Docks > RaidLens before the next pull.\n";
}
int wmain(int argc,wchar_t** argv){
    int status=0;
    try{
        wstring mode=argc==2?argv[1]:L"";
        if(argc==1){
            cout<<"RaidLens 0.4.7 for OBS 33 (Windows x64)\n"
                <<"H  Install for Heroic only, enabling automatic recording\n"
                <<"I  Install and preserve current recording rules\n"
                <<"R  Roll back to the previous plugin and settings\n"
                <<"Enter H, I or R, or press Enter to cancel: ";
            string answer;getline(cin,answer);
            if(answer=="H"||answer=="h")mode=L"-HeroicTest";
            else if(answer=="I"||answer=="i")mode=L"-Install";
            else if(answer=="R"||answer=="r")mode=L"-Rollback";
            else return 0;
        }
        require(mode==L"-HeroicTest"||mode==L"-Install"||mode==L"-Rollback","Invalid setup mode.");
        ensureClosed();
        auto root=envPath(L"ProgramData")/L"plugins"/L"raidlens",config=envPath(L"APPDATA")/L"plugin_config"/L"raidlens";
        Targets dest{root/L"bin"/L"64bit"/names[0],root/L"data"/L"locale"/names[1],config/names[2]};
        if(mode==L"-Rollback")rollback(config/L"Backups",dest);
        else install(config/L"Backups",dest,mode==L"-HeroicTest");
    }catch(const exception& e){cerr<<"Setup stopped. "<<e.what()<<"\n";status=1;}
    if(argc==1){cout<<"Press Enter to exit.";string line;getline(cin,line);}
    return status;
}
