// SPDX-License-Identifier: GPL-2.0-or-later
// Uses the public OBS frontend C API and Qt 6's foreign-window interface.
// Only the Windows x64 MSVC Qt ABI is supported by this adapter.
#pragma once
#include "watcher.hpp"
namespace rl {
template<class F> bool symbol(F& target,HMODULE dll,const char* name){
    target=dll?reinterpret_cast<F>(GetProcAddress(dll,name)):nullptr;
    return target!=nullptr;
}
using Callback=void(*)(int,void*);
using Progress=bool(*)(void*,float);
struct Api {
    void* (*recordOutput)()=nullptr;
    void* (*streamOutput)()=nullptr;
    void (*releaseOutput)(void*)=nullptr;
    void* (*encoder)(void*)=nullptr;
    const char* (*encoderId)(void*)=nullptr;
    unsigned (*width)(void*)=nullptr,(*height)(void*)=nullptr;
    void* (*video)(void*)=nullptr;
    double (*rate)(void*)=nullptr;
    bool (*streaming)()=nullptr;
    char* (*last)()=nullptr;
    void (*freeMem)(void*)=nullptr;
    void* (*settings)(void*)=nullptr;
    void* (*json)(const char*)=nullptr;
    const char* (*value)(void*,const char*)=nullptr;
    void (*releaseData)(void*)=nullptr;
    bool (*make)(void**,const char*,const char*)=nullptr;
    bool (*remux)(void*,Progress,void*)=nullptr;
    void (*destroy)(void*)=nullptr;
    bool (*add)(const char*,const char*,void*)=nullptr;
    void (*remove)(const char*)=nullptr;
    void (*subscribe)(Callback,void*)=nullptr;
    void (*unsubscribe)(Callback,void*)=nullptr;
    bool (*active)()=nullptr;
    bool (*paused)()=nullptr;
    void (*start)()=nullptr;
    void (*stop)()=nullptr;
    void* (*wrap)(uintptr_t)=nullptr;
    void* (*container)(void*,void*,uint32_t)=nullptr;
    void (*attribute)(void*,int,bool)=nullptr;
    uintptr_t (*nativeId)(void*)=nullptr;
    void (*minimum)(void*,int,int)=nullptr;
    void (*resize)(void*,int,int)=nullptr;
    void (*dispose)(void*)=nullptr;
    void (*log)(int,const char*,...)=nullptr;
    void* createWidget(HWND hwnd,int height){
        void *win=wrap(reinterpret_cast<uintptr_t>(hwnd));
        if(!win)return nullptr;
        void *widget=container(win,nullptr,0);
        if(!widget){dispose(win);return nullptr;}
        // Give the wrapper its own native surface before Qt shows it. Without this
        // the foreign HWND can be a sibling of an opaque OBS dock after restore.
        attribute(widget,100,true); // Qt::WA_NativeWindow
        minimum(widget,306,175);resize(widget,360,height);
        if(!nativeId(widget)){dispose(widget);return nullptr;}
        return widget;
    }
    bool resolve(){
        auto obs=GetModuleHandleW(L"obs.dll"), fe=GetModuleHandleW(L"obs-frontend-api.dll");
        auto gui=GetModuleHandleW(L"Qt6Gui.dll"), widgets=GetModuleHandleW(L"Qt6Widgets.dll");
        auto core=GetModuleHandleW(L"Qt6Core.dll");
        symbol(log,obs,"blog");
        symbol(paused,fe,"obs_frontend_recording_paused");
        return symbol(recordOutput,fe,"obs_frontend_get_recording_output") &&
            symbol(streamOutput,fe,"obs_frontend_get_streaming_output") &&
            symbol(streaming,fe,"obs_frontend_streaming_active") &&
            symbol(last,fe,"obs_frontend_get_last_recording") && symbol(freeMem,obs,"bfree") &&
            symbol(releaseOutput,obs,"obs_output_release") && symbol(encoder,obs,"obs_output_get_video_encoder") &&
            symbol(encoderId,obs,"obs_encoder_get_id") && symbol(width,obs,"obs_encoder_get_width") &&
            symbol(height,obs,"obs_encoder_get_height") && symbol(video,obs,"obs_encoder_video") &&
            symbol(rate,obs,"video_output_get_frame_rate") && symbol(settings,obs,"obs_output_get_settings") &&
            symbol(json,obs,"obs_data_create_from_json") && symbol(value,obs,"obs_data_get_string") &&
            symbol(releaseData,obs,"obs_data_release") &&
            symbol(make,obs,"media_remux_job_create") && symbol(remux,obs,"media_remux_job_process") &&
            symbol(destroy,obs,"media_remux_job_destroy") &&
            symbol(add,fe,"obs_frontend_add_dock_by_id") &&
            symbol(remove,fe,"obs_frontend_remove_dock") &&
            symbol(subscribe,fe,"obs_frontend_add_event_callback") &&
            symbol(unsubscribe,fe,"obs_frontend_remove_event_callback") &&
            symbol(active,fe,"obs_frontend_recording_active") &&
            symbol(start,fe,"obs_frontend_recording_start") &&
            symbol(stop,fe,"obs_frontend_recording_stop") &&
            symbol(wrap,gui,"?fromWinId@QWindow@@SAPEAV1@_K@Z") &&
            symbol(container,widgets,"?createWindowContainer@QWidget@@SAPEAV1@PEAVQWindow@@PEAV1@V?$QFlags@W4WindowType@Qt@@@@@Z") &&
            symbol(attribute,widgets,"?setAttribute@QWidget@@QEAAXW4WidgetAttribute@Qt@@_N@Z") &&
            symbol(nativeId,widgets,"?winId@QWidget@@QEBA_KXZ") &&
            symbol(minimum,widgets,"?setMinimumSize@QWidget@@QEAAXHH@Z") &&
            symbol(resize,widgets,"?resize@QWidget@@QEAAXHH@Z") &&
            symbol(dispose,core,"?deleteLater@QObject@@QEAAXXZ");
    }
};
inline Api api;
inline bool legacyRunning(){
    for(const auto *name:{L"Local\\WoWOBSAutoClip.ConfiguredHelper",L"Local\\WoWOBSAutoClip.Watcher"}){
        auto h=OpenMutexW(SYNCHRONIZE,FALSE,name);
        if(h){CloseHandle(h);return true;}
        if(GetLastError()==ERROR_ACCESS_DENIED)return true;
    }
    return false;
}
struct DataRef {
    void* ptr;
    ~DataRef(){if(ptr)api.releaseData(ptr);}
    string get(const char* key)const{
        auto v=ptr?api.value(ptr,key):nullptr;
        return v?v:"";
    }
};
struct OutputRef {
    void* ptr;
    ~OutputRef(){if(ptr)api.releaseOutput(ptr);}
    void* encoder()const{return ptr?api.encoder(ptr):nullptr;}
    wstring path()const{
        if(!ptr)return {};
        DataRef d{api.settings(ptr)};
        return wide(d.get("path"));
    }
};
enum class Encoding {Idle,Stream,Record,Shared,Dedicated,Unknown};
inline Encoding encoderStatus(){
    if(!api.streaming || !api.active)return Encoding::Idle;
    bool s=api.streaming(),r=api.active();
    if(!s || !r)return s?Encoding::Stream:r?Encoding::Record:Encoding::Idle;
    OutputRef stream{api.streamOutput()},rec{api.recordOutput()};
    auto x=stream.encoder(),y=rec.encoder();
    if(!x || !y)return Encoding::Unknown;
    return x==y?Encoding::Shared:Encoding::Dedicated;
}
} // namespace rl
