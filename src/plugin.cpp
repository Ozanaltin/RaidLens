// SPDX-License-Identifier: GPL-2.0-or-later
#include "dock.hpp"
using namespace rl;
static_assert(sizeof(void*)==8,"Build RaidLens for x64");
#define API extern "C" __declspec(dllexport)
namespace {
constexpr const char *dockId="raidlens.automation.v1";
HINSTANCE instance=nullptr;
Dock *dock=nullptr;
AutomationHotkey hotkey;
ULONG_PTR gdip=0;
void *module=nullptr;
bool installed=false;
std::atomic_bool exiting{false};
void eventCallback(int kind,void* ptr){
    // OBS 33 public obs_frontend_event enum.
    auto d=static_cast<Dock*>(ptr);
    if(kind==7)d->ended=true; // OBS_FRONTEND_EVENT_RECORDING_STOPPED
    if(kind==15 && !exiting)hotkey.loadProfile(); // OBS_FRONTEND_EVENT_PROFILE_CHANGED
    if(kind==17){exiting=true;d->closing=true;hotkey.remove();d->front.close();} // OBS_FRONTEND_EVENT_EXIT
}
void release(){
    hotkey.remove();
    if(installed&&!exiting){
        api.unsubscribe(eventCallback,dock);
        api.remove(dockId);
    }
    installed=false;
    if(dock){
        if(dock->hwnd)DestroyWindow(dock->hwnd);
        delete dock;dock=nullptr;
    }
    if(instance)UnregisterClassW(L"RaidLensNativeDockV1",instance);
    if(gdip){GdiplusShutdown(gdip);gdip=0;}
}
}
API void obs_module_set_pointer(void *p){module=p;}
API void *obs_current_module(){return module;}
API uint32_t obs_module_ver(){return 33u<<24;}
API const char *obs_module_name(){return "RaidLens";}
API const char *obs_module_description(){return "WoW Retail raid and Mythic+ recording rules for OBS";}
API const char *obs_module_author(){return "Ozan Altin";}
API bool obs_module_load(){
    if(installed)return true;
    try{
        if(!api.resolve()||!ob.resolve()){
            if(api.log)api.log(100,"[RaidLens] OBS 33 / Qt 6 Windows frontend required.");
            return false;
        }
        exiting=false;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&obs_module_load),&instance);
        GdiplusStartupInput in;
        if(GdiplusStartup(&gdip,&in,nullptr)!=Ok)return false;
        dock=new Dock();
        // Native OBS portable installations keep their own settings and history.
        char* (*configPath)(void*,const char*)=nullptr;
        if(module && symbol(configPath,GetModuleHandleW(L"obs.dll"),"obs_module_get_config_path")){
            if(auto p=configPath(module,"settings.ini")){
                auto file=fs::absolute(fs::path(wide(p))).lexically_normal();api.freeMem(p);
                if(!file.empty())dock->settings.file=file.wstring();
            }
        }
        if(!dock->create(instance)){release();return false;}
        void *widget=api.createWidget(dock->hwnd,height);
        if(!widget){release();return false;}
        dock->hostWindow=reinterpret_cast<HWND>(api.nativeId(widget));
        if(!api.add(dockId,"RaidLens",widget)){
            api.dispose(widget);release();return false;
        }
        installed=true;
        api.subscribe(eventCallback,dock);
        hotkey.install(dock->hwnd);
        if(api.log)api.log(300,"[RaidLens] 0.4.7 dock loaded. Mode: %s",!dock->engine.rules.enabled?"off":dock->engine.rules.preview?"preview":"live");
        return true;
    }catch(...){release();return false;}
}
API void obs_module_unload(){release();}

