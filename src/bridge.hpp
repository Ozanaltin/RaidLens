// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "exporter.hpp"
#include <map>
#include <set>
#include <iomanip>
#include <sstream>
#include <functional>
#include <shellapi.h>
namespace rl {
using P=void*;
using C=const char*;
using VisitSource=bool(*)(P,P);
using VisitItem=bool(*)(P,P,P);
using Signal=void(*)(P,P);
using HotkeyCallback=void(*)(P,size_t,P,bool);
struct V2 {float x,y;};
#define RL_OBS(X) \
X(size_t,obs_hotkey_register_frontend,C,C,HotkeyCallback,P) X(void,obs_hotkey_unregister,size_t) X(void,obs_hotkey_load,size_t,P) \
X(P,obs_data_get_obj,P,C) X(i64,obs_data_get_int,P,C) X(bool,obs_data_get_bool,P,C) \
X(P,obs_data_get_array,P,C) X(size_t,obs_data_array_count,P) X(P,obs_data_array_item,P,size_t) X(void,obs_data_array_release,P) \
X(P,obs_get_output_source,uint32_t) X(void,obs_enum_sources,VisitSource,P) X(void,obs_enum_scenes,VisitSource,P) \
X(C,obs_source_get_name,P) X(C,obs_source_get_uuid,P) X(C,obs_source_get_unversioned_id,P) X(P,obs_get_source_by_uuid,C) \
X(P,obs_source_get_settings,P) X(P,obs_source_get_ref,P) X(void,obs_source_release,P) X(bool,obs_source_muted,P) \
X(uint64_t,obs_source_get_audio_timestamp,P) X(bool,obs_source_active,P) X(bool,obs_source_audio_active,P) X(uint32_t,obs_source_get_output_flags,P) \
X(uint32_t,obs_source_get_audio_mixers,P) X(void,obs_source_set_audio_mixers,P,uint32_t) \
X(bool,obs_source_get_monitoring_enabled,P) X(P,obs_scene_from_source,P) X(P,obs_group_from_source,P) \
X(void,obs_scene_enum_items,P,VisitItem,P) X(P,obs_sceneitem_get_source,P) X(bool,obs_sceneitem_visible,P) \
X(P,obs_sceneitem_get_private_settings,P) X(void,obs_data_set_string,P,C,C) \
X(P,obs_scene_add_group,P,C) X(P,obs_scene_add,P,P) X(void,obs_sceneitem_remove,P) \
X(bool,obs_sceneitem_set_visible,P,bool) X(bool,obs_sceneitem_set_locked,P,bool) X(bool,obs_sceneitem_locked,P) \
X(void,obs_sceneitem_set_pos,P,const V2*) X(void,obs_sceneitem_set_scale,P,const V2*) \
X(void,obs_sceneitem_set_order,P,int) X(uint32_t,obs_source_get_width,P) X(uint32_t,obs_source_get_height,P) \
X(P,obs_source_create,C,C,P,P) X(C,obs_get_latest_input_type_id,C) \
X(P,obs_output_get_audio_encoder,P,size_t) X(void,obs_output_set_audio_encoder,P,P,size_t) \
X(P,obs_encoder_get_ref,P) X(void,obs_encoder_release,P) X(size_t,obs_encoder_get_mixer_index,P) \
X(P,obs_audio_encoder_create,C,C,P,size_t,P) X(void,obs_encoder_set_audio,P,P) X(P,obs_get_audio) \
X(P,obs_get_signal_handler) X(void,signal_handler_connect,P,C,Signal,P) X(void,signal_handler_disconnect,P,C,Signal,P) \
X(bool,calldata_get_data,P,C,P,size_t) X(C,config_get_string,P,C,C) X(i64,config_get_int,P,C,C) \
X(void,config_set_int,P,C,C,i64) X(bool,config_has_user_value,P,C,C) X(void,config_remove_value,P,C,C)
#define RL_FE(X) \
X(P,obs_frontend_get_current_scene) X(char*,obs_frontend_get_current_scene_collection) \
X(P,obs_frontend_get_profile_config) X(bool,obs_frontend_replay_buffer_active) X(void,obs_frontend_save)
struct Bridge {
#define DECL(T,F,...) T (*F)(__VA_ARGS__)=nullptr;
    RL_OBS(DECL) RL_FE(DECL)
#undef DECL
    bool ready=false;
    bool resolve(){
        auto lib=GetModuleHandleW(L"obs.dll"),fe=GetModuleHandleW(L"obs-frontend-api.dll");
#define CORE(T,F,...) if(!symbol(F,lib,#F)){if(api.log)api.log(100,"[RaidLens] Missing %s",#F);return false;}
#define FRONT(T,F,...) if(!symbol(F,fe,#F)){if(api.log)api.log(100,"[RaidLens] Missing %s",#F);return false;}
        RL_OBS(CORE) RL_FE(FRONT)
#undef FRONT
#undef CORE
        return ready=true;
    }
};
#undef RL_OBS
#undef RL_FE
inline Bridge ob;
inline string str(C s){return s?s:"";}
struct SourceRef {P p; ~SourceRef(){if(p)ob.obs_source_release(p);}};
struct Arr {P p;~Arr(){if(p)ob.obs_data_array_release(p);}
    size_t size()const{return p?ob.obs_data_array_count(p):0;}
    DataRef at(size_t i)const{return {p&&i<size()?ob.obs_data_array_item(p,i):nullptr};}};
inline DataRef sub(const DataRef& d,C k){return {d.ptr?ob.obs_data_get_obj(d.ptr,k):nullptr};}
inline i64 num(const DataRef& d,C k){return d.ptr?ob.obs_data_get_int(d.ptr,k):0;}
inline bool flag(const DataRef& d,C k){return d.ptr&&ob.obs_data_get_bool(d.ptr,k);}
inline string sid(P s){return s?str(ob.obs_source_get_uuid(s)):"";}
inline string stype(P s){return s?str(ob.obs_source_get_unversioned_id(s)):"";}
inline wstring sname(P s){return s?wide(str(ob.obs_source_get_name(s))):L"";}
inline string collection(){
    char* n=ob.obs_frontend_get_current_scene_collection();string s=str(n);if(n)api.freeMem(n);return s;
}
inline string flat(string s){for(auto &c:s)if((unsigned char)c<32)c=' ';return s;}
template<class Fn> inline bool atomicWrite(const fs::path &p, Fn fn){
    try{
        if(p.empty())return false;
        fs::create_directories(p.parent_path());
        auto tmp=p.wstring()+L".writing";
        std::ofstream out(fs::path(tmp),std::ios::binary|std::ios::trunc);
        if(!out)return false;
        fn(out);out.close();
        return out&&MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }catch(...){return false;}
}
inline wstring clipText(HWND host){
    if(!OpenClipboard(host))return {};
    wstring s;
    if(auto data=GetClipboardData(CF_UNICODETEXT)){
        auto n=GlobalSize(data)/sizeof(wchar_t);
        if(n && n<8192)if(auto p=(wchar_t*)GlobalLock(data)){s.assign(p,wcsnlen(p,n));GlobalUnlock(data);}
    }
    CloseClipboard();return s;
}
inline bool copyText(HWND host,const wstring& s){
    if(s.empty()||!OpenClipboard(host))return false;
    auto n=(s.size()+1)*sizeof(wchar_t);auto h=GlobalAlloc(GMEM_MOVEABLE,n);
    bool ok=false;
    if(h){
        if(auto p=GlobalLock(h)){memcpy(p,s.c_str(),n);GlobalUnlock(h);
            ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,h);}
        if(!ok)GlobalFree(h);
    }
    CloseClipboard();return ok;
}
inline bool launch(HWND h,const wstring& dest){
    return (INT_PTR)ShellExecuteW(h,L"open",dest.c_str(),nullptr,nullptr,SW_SHOWNORMAL)>32;
}
inline string readSmall(const fs::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    auto n=f.tellg();if(!f||n<=0||n>1024*1024)return {};
    f.seekg(0);string t(size_t(n),'\0');if(!f.read(t.data(),n))return {};
    return t;
}
} // namespace rl
