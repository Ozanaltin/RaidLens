// SPDX-License-Identifier: GPL-2.0-or-later
// Private libobs instance, synthetic profiles and a hidden dock. No OS keystrokes.
#include "../src/dock.hpp"
#include <cassert>
using namespace rl;
static P profile=nullptr;
static bool recording=false;
static int starts=0,stops=0;

int wmain(int argc,wchar_t** args){
    assert(argc==2);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    fs::path bin(args[1]),dir=fs::absolute(fs::path("build")/uuid());
    fs::create_directories(dir);
    fs::current_path(bin);
    SetDllDirectoryW(args[1]);
    assert(LoadLibraryW(join(args[1],L"obs-frontend-api.dll").c_str()));
    assert(LoadLibraryW(join(args[1],L"Qt6Widgets.dll").c_str()));
    assert(api.resolve()&&ob.resolve());
    auto lib=GetModuleHandleW(L"obs.dll");
#define GET(T,F,...) T (*F)(__VA_ARGS__);assert(symbol(F,lib,#F))
    GET(bool,obs_startup,C,C,P);GET(void,obs_shutdown);
    GET(int,config_open_string,P*,C);GET(void,config_close,P);
    GET(P,obs_hotkey_save,size_t);
    GET(void,obs_hotkey_trigger_routed_callback,size_t,bool);
    GET(void,obs_hotkey_enable_callback_rerouting,bool);
    GET(C,obs_hotkey_get_description,P);GET(C,obs_hotkey_get_name,P);
    using Visit=bool(*)(P,size_t,P);
    GET(void,obs_enum_hotkeys,Visit,P);
#undef GET
    assert(obs_startup("en-US",utf8(dir).c_str(),nullptr));
    ULONG_PTR token=0;GdiplusStartupInput in;
    assert(GdiplusStartup(&token,&in,nullptr)==Ok);
    ob.obs_frontend_get_profile_config=[](){return profile;};
    api.active=[](){return recording;};api.paused=[](){return false;};api.stop=[](){++stops;};
    api.start=[](){++starts;};api.streaming=[](){return false;};
    api.recordOutput=nullptr;api.last=[]()->char*{return nullptr;};
    auto inst=GetModuleHandleW(nullptr);
    {
        Dock d;
        d.settings.file=(dir/"settings.ini").wstring();
        d.settings.folder=dir.wstring();
        assert(d.create(inst)&&!IsWindowVisible(d.hwnd));
        AutomationHotkey key;
        assert(!config_open_string(&profile,"[Hotkeys]\n"));
        key.install(d.hwnd);assert(key.id!=SIZE_MAX);
        const auto id=key.id;
        key.install(d.hwnd);assert(key.id==id);
        struct Probe {size_t id;P found;};
        auto lookup=[&](){
            Probe p{id,nullptr};
            obs_enum_hotkeys([](P data,size_t n,P h){
                auto &probe=*static_cast<Probe*>(data);
                if(n==probe.id)probe.found=h;
                return true;
            },&p);
            return p.found;
        };
        auto entry=lookup();assert(entry);
        assert(str(obs_hotkey_get_name(entry))==AutomationHotkey::name);
        assert(str(obs_hotkey_get_description(entry))=="Toggle RaidLens");
        auto count=[&](){return Arr{obs_hotkey_save(id)}.size();};
        assert(!count());
        auto load=[&](C ini){
            config_close(profile);profile=nullptr;
            assert(!config_open_string(&profile,ini));
            key.loadProfile();
        };
        load("[Hotkeys]\nRaidLens.ToggleAutomation={\"bindings\":[{\"key\":\"OBS_KEY_F19\"},{\"key\":\"OBS_KEY_F20\",\"control\":true}]}\n");
        {
            Arr saved{obs_hotkey_save(id)};
            assert(saved.size()==2 && saved.at(0).get("key")=="OBS_KEY_F19");
            auto second=saved.at(1);
            assert(second.get("key")=="OBS_KEY_F20" && flag(second,"control"));
        }
        load("[Hotkeys]\n");assert(!count());
        load("[Hotkeys]\nRaidLens.ToggleAutomation={\"bindings\":[{\"key\":\"OBS_KEY_F21\"}]}\n");
        assert(count()==1);
        obs_hotkey_enable_callback_rerouting(true);
        auto trigger=[&](bool down){obs_hotkey_trigger_routed_callback(id,down);};
        auto dispatch=[&](){
            MSG m{};int n=0;
            while(PeekMessageW(&m,d.hwnd,AutomationHotkey::message,AutomationHotkey::message,PM_REMOVE)){
                DispatchMessageW(&m);++n;
            }
            return n;
        };
        auto press=[&](){trigger(true);trigger(false);assert(dispatch()==1);};
        auto& r=d.engine.rules;
        d.click(TryKey);assert(d.demo.example.present);
        d.changePage(2);
        trigger(true);trigger(true);
        assert(!r.enabled && dispatch()==1);
        assert(r.enabled && r.preview && !d.demo.example.present && d.page==2);
        trigger(true);trigger(false);assert(dispatch()==0 && r.enabled);
        Rules saved;d.settings.load(saved);assert(saved.enabled);
        recording=true;press();assert(!r.enabled && d.reading && d.page==2);
        d.engine.tick(mono(),utc(),mono());
        assert(!stops && !starts && recording);
        d.settings.load(saved);assert(!saved.enabled);
        d.changePage(0);d.click(LiveTimer);assert(!d.reading);
        recording=false;press();assert(d.reading && r.enabled);
        d.click(Arm);assert(!r.enabled && !d.reading);
        press();assert(r.enabled && d.reading);
        r.preview=false;
        d.engine.state=State::Live;d.engine.began=mono();recording=true;
        d.engine.waiting=Event{Kind::Raid,utc(),3492,16};
        press();assert(!r.enabled && !d.engine.waiting && !d.reading);
        d.engine.tick(mono(),utc(),mono());
        assert(stops==1 && !starts && d.engine.state==State::Stopping);
        press();assert(!r.enabled);
        recording=false;d.engine.stopped();
        trigger(true);d.closing=true;
        key.remove();key.remove();assert(!lookup());
        assert(dispatch()==1 && !r.enabled);
        obs_hotkey_enable_callback_rerouting(false);
        config_close(profile);profile=nullptr;
        DestroyWindow(d.hwnd);
    }
    UnregisterClassW(L"RaidLensNativeDockV1",inst);GdiplusShutdown(token);
    obs_shutdown();
    puts("PASS: native OBS hotkey, profiles, press/release, hidden dock, history, persistence, manual and owned recordings, teardown.");
}
