// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "bridge.hpp"
namespace rl {
struct AudioRow {
    string id;wstring name,group,status;
    bool global=false;
    bool operator==(const AudioRow&)const=default;
};
using Ids=std::set<string>;
struct SceneInfo {
    string id,collectionId;
    std::vector<std::pair<string,wstring>> scenes;
    std::vector<AudioRow> audio;
    bool cover=false,locked=false;
    string coverId;
    bool operator==(const SceneInfo&)const=default;
};
inline bool isAudio(P src){
    // OBS_SOURCE_AUDIO. Also include optional audio on game/window capture.
    if(ob.obs_source_get_output_flags(src)&2)return true;
    auto type=stype(src);
    if(type=="game_capture"||type=="window_capture"||type=="browser_source"){
        DataRef cfg{ob.obs_source_get_settings(src)};
        return flag(cfg,type=="browser_source"?"reroute_audio":"capture_audio");
    }
    return false;
}
inline bool hasMark(P item){
    DataRef priv{ob.obs_sceneitem_get_private_settings(item)};
    return priv.get("raidlens_owner")=="chat-cover-v1";
}
struct Inventory {
    SceneInfo info;Ids seen,visited,globals;wstring path;
    static bool scene(P ctx,P src){
        auto& i=static_cast<Inventory*>(ctx)->info;
        if(ob.obs_scene_from_source(src))i.scenes.emplace_back(sid(src),sname(src));
        return true;
    }
    void add(P s,bool global){
        auto id=sid(s);
        if(id.empty()||!seen.insert(id).second)return;
        wstring state;
        if(ob.obs_source_muted(s))state=L"Muted";
        else if(!ob.obs_source_get_audio_mixers(s)&&ob.obs_source_get_monitoring_enabled(s))state=L"Monitor only";
        else if(!ob.obs_source_active(s))state=L"Inactive";
        else if(!ob.obs_source_audio_active(s))state=L"Unavailable";
        else if(!ob.obs_source_get_audio_timestamp(s))state=L"No signal";
        info.audio.push_back({id,sname(s),global?L"Global devices":path,state,global});
    }
    static bool item(P,P it,P ctx){
        auto& inv=*static_cast<Inventory*>(ctx);auto s=ob.obs_sceneitem_get_source(it);if(!s)return true;
        auto id=sid(s);auto nested=ob.obs_group_from_source(s);
        if(nested&&hasMark(it)){
            if(inv.path.empty()){
                inv.info.cover=ob.obs_sceneitem_visible(it);
                inv.info.locked=ob.obs_sceneitem_locked(it);inv.info.coverId=id;
            }
            return true;
        }
        if(!nested)nested=ob.obs_scene_from_source(s);
        if(nested){
            if(inv.visited.size()>=256||!inv.visited.insert(id).second)return true;
            auto prev=inv.path;inv.path+=(prev.empty()?L"":L" / ")+sname(s);
            ob.obs_scene_enum_items(nested,item,ctx);inv.path=prev;
        }else if(!inv.globals.count(id)&&isAudio(s))inv.add(s,false);
        return true;
    }
    SceneInfo load(const string& pick){
        info.collectionId=collection();
        ob.obs_enum_scenes(scene,this);
        info.id=pick;
        if(info.id.empty()||std::none_of(info.scenes.begin(),info.scenes.end(),[&](auto &v){return v.first==info.id;})){
            SourceRef current{ob.obs_frontend_get_current_scene()};info.id=sid(current.p);
        }
        for(int i=1;i<=6;++i){SourceRef s{ob.obs_get_output_source(i)};if(s.p&&isAudio(s.p))globals.insert(sid(s.p));}
        if(!info.id.empty()){
            SourceRef root{ob.obs_get_source_by_uuid(info.id.c_str())};
            if(auto scene=root.p?ob.obs_scene_from_source(root.p):nullptr){
                visited.insert(info.id);ob.obs_scene_enum_items(scene,item,this);
            }
        }
        for(int i=1;i<=6;++i){SourceRef s{ob.obs_get_output_source(i)};if(s.p&&globals.count(sid(s.p)))add(s.p,true);}
        return std::move(info);
    }
};
struct MixChoices {
    string selected;
    bool custom=false;
    std::map<string,Ids> allow;
};
struct Studio {
    fs::path file;SceneInfo info;
    std::map<string,MixChoices> options;
    wstring note;bool failed=false;
    MixChoices& prefs(){return options[info.collectionId];}
    Ids& selected(){return prefs().allow[info.id];}
    bool custom(){return prefs().custom;}
    void init(const wstring& ini){
        if(ini.empty()||!ob.ready)return;
        file=fs::path(ini).parent_path()/L"mix-v1.txt";std::ifstream f(file,std::ios::binary);string line;
        while(getline(f,line)){
            std::istringstream in(line);string col,id,source;char kind;
            if(!(in>>kind>>std::quoted(col)>>std::quoted(id)))continue;
            if(kind=='C'){int n=0;if(in>>n){options[col].custom=n==1;options[col].selected=id;}}
            if(kind=='S'&&in>>std::quoted(source))options[col].allow[id].insert(source);
        }
    }
    void save(){
        failed=!atomicWrite(file,[&](auto &out){
            for(auto& [c,p]:options){
                out<<"C "<<std::quoted(flat(c))<<' '<<std::quoted(p.selected)<<' '<<p.custom<<'\n';
                for(auto& [id,list]:p.allow)for(auto& s:list)
                    out<<"S "<<std::quoted(flat(c))<<' '<<std::quoted(id)<<' '<<std::quoted(s)<<'\n';
            }
        });
    }
    bool refresh(){
        if(!ob.ready||file.empty())return false;
        auto col=collection();auto& p=options[col];
        auto next=Inventory{}.load(p.selected);
        if(!p.custom||p.selected.empty())p.selected=next.id;
        if(next==info)return false;
        info=std::move(next);return true;
    }
    void pick(const string& id){prefs().selected=id;note.clear();refresh();save();}
    void toggle(const string& id){
        auto& list=selected();if(!list.erase(id))list.insert(id);save();
    }
    Ids allowed(){
        Ids result;
        if(prefs().selected!=info.id)return result;
        for(auto& row:info.audio)if(selected().count(row.id))result.insert(row.id);
        return result;
    }
};
inline unsigned bitFor(int track){return track>=1&&track<=6?1u<<(track-1):0u;}
inline int availableTrack(unsigned reserved,unsigned rec){
    if(!rec||rec>63||(rec&(rec-1)))return 0;
    for(int i=6;i>0;--i)if((rec&bitFor(i))&&!(reserved&bitFor(i)))return i;
    for(int i=6;i>0;--i)if(!(reserved&bitFor(i)))return i;
    return 0;
}
inline unsigned route(unsigned original,unsigned bit,bool allow){return allow?original|bit:original&~bit;}
// Only the selected recording mixer bit is borrowed. The primary stream, VOD
// and additional stream mixers are excluded even when the stream is still idle.
struct AudioRoute {
    P output=nullptr,oldEncoder=nullptr,replacement=nullptr;
    unsigned bit=0,original=0;
    bool configChanged=false,hadSetting=false,hooked=false;
    std::recursive_mutex gate;Ids allowed;
    std::map<string,bool> before;
    i64 next=0;
    static bool each(P ctx,P s){static_cast<AudioRoute*>(ctx)->routeOne(s);return true;}
    static void created(P ctx,P data){
        P s=nullptr;if(ob.calldata_get_data(data,"source",&s,sizeof(s))&&s)static_cast<AudioRoute*>(ctx)->routeOne(s);
    }
    void routeOne(P s){
        if(!(ob.obs_source_get_output_flags(s)&2)&&!isAudio(s))return;
        auto id=sid(s);if(id.empty())return;
        std::lock_guard g(gate);if(!bit)return;
        unsigned old=ob.obs_source_get_audio_mixers(s);
        unsigned wanted=route(old,bit,allowed.count(id)>0);
        before.try_emplace(id,(old&bit)!=0);
        if(wanted!=old)ob.obs_source_set_audio_mixers(s,wanted);
    }
    void restoreConfig(){
        if(!configChanged)return;
        auto cfg=ob.obs_frontend_get_profile_config();
        if(cfg && ob.config_get_int(cfg,"AdvOut","RecTracks")==bit){
            if(hadSetting)ob.config_set_int(cfg,"AdvOut","RecTracks",original);
            else ob.config_remove_value(cfg,"AdvOut","RecTracks");
        }
        configChanged=false;
    }
    void restore(bool save=true){
        if(!bit&&!output)return;
        restoreConfig();
        if(hooked){
            auto sh=ob.obs_get_signal_handler();
            for(auto key:{"source_create","source_load"})ob.signal_handler_disconnect(sh,key,created,this);
            hooked=false;
        }
        unsigned track=0;
        {std::lock_guard g(gate);track=bit;bit=0;}
        if(output&&oldEncoder&&!api.active()){
            auto enc=ob.obs_output_get_audio_encoder(output,0);
            if(enc&&ob.obs_encoder_get_mixer_index(enc)<6 && bitFor(int(ob.obs_encoder_get_mixer_index(enc))+1)==track)
                ob.obs_output_set_audio_encoder(output,oldEncoder,0);
        }
        for(auto &entry:before){
            SourceRef s{ob.obs_get_source_by_uuid(entry.first.c_str())};
            if(!s.p)continue;
            auto now=ob.obs_source_get_audio_mixers(s.p),old=route(now,track,entry.second);
            if(now!=old)ob.obs_source_set_audio_mixers(s.p,old);
        }
        before.clear();allowed.clear();
        if(oldEncoder)ob.obs_encoder_release(oldEncoder);
        if(replacement)ob.obs_encoder_release(replacement);
        if(output)api.releaseOutput(output);
        output=oldEncoder=replacement=nullptr;
        if(save&&track)ob.obs_frontend_save();
    }
    static unsigned protectedTracks(P cfg){
        int stream=int(ob.config_get_int(cfg,"AdvOut","TrackIndex"));
        int vod=int(ob.config_get_int(cfg,"AdvOut","VodTrackIndex"));
        unsigned mask=bitFor(stream)|bitFor(vod)|unsigned(ob.config_get_int(cfg,"AdvOut","StreamMultiTrackAudioMixes"));
        if(!bitFor(stream))mask|=1;
        if(!bitFor(vod))mask|=2;
        if(api.streaming()){
            OutputRef streamOut{api.streamOutput()};if(!streamOut.ptr)return 63;
            for(size_t n=0;n<6;n++){
                auto enc=ob.obs_output_get_audio_encoder(streamOut.ptr,n);if(!enc)break;
                auto mix=ob.obs_encoder_get_mixer_index(enc);if(mix<6)mask|=1u<<mix;
            }
        }
        return mask;
    }
    string begin(Studio& ui){
        if(!ob.ready||ui.file.empty())return {};
        ui.refresh();if(!ui.custom())return {};
        next=0;allowed=ui.allowed();if(allowed.empty())return "Choose audio sources or use OBS default";
        if(ob.obs_frontend_replay_buffer_active())return "Replay buffer active - mix unavailable";
        P cfg=ob.obs_frontend_get_profile_config();
        if(!cfg||str(ob.config_get_string(cfg,"Output","Mode"))!="Advanced"||
            str(ob.config_get_string(cfg,"AdvOut","RecType"))!="Standard"||
            str(ob.config_get_string(cfg,"AdvOut","RecFormat2"))=="flv")return "Custom mix needs Advanced / Standard MKV";
        original=unsigned(ob.config_get_int(cfg,"AdvOut","RecTracks"));
        auto track=availableTrack(protectedTracks(cfg),original);
        if(!track)return "Select one recording track and leave a free mix";
        output=api.recordOutput();if(!output)return "No recording output";
        if(ob.obs_output_get_audio_encoder(output,1)){restore();return "Multiple recording tracks in use";}
        auto enc=ob.obs_output_get_audio_encoder(output,0);
        if(enc)oldEncoder=ob.obs_encoder_get_ref(enc);
        // OBS reuses its initialized file output during streaming. Borrow only
        // its first audio slot, then reattach the original when recording stops.
        if(api.streaming()&&!enc){restore();return "No active OBS recording mix";}
        bit=bitFor(track);
        auto fail=[&](const char *why){restore();return string(why);};
        if(enc && ob.obs_encoder_get_mixer_index(enc)!=size_t(track-1)){
            auto key="Track"+to_string(track)+"Bitrate";
            auto kbps=ob.config_get_int(cfg,"AdvOut",key.c_str());
            auto json="{\"bitrate\":"+to_string(kbps>0?kbps:160)+"}";
            DataRef settings{api.json(json.c_str())};
            replacement=ob.obs_audio_encoder_create(api.encoderId(enc),"RaidLens audio",settings.ptr,track-1,nullptr);
            if(!replacement||!oldEncoder)return fail("Recording audio encoder unavailable");
            ob.obs_encoder_set_audio(replacement,ob.obs_get_audio());
            ob.obs_output_set_audio_encoder(output,replacement,0);
            if(ob.obs_output_get_audio_encoder(output,0)!=replacement)return fail("Recording audio slot is locked");
        }
        // When no output is active OBS rebuilds the file output at StartRecording.
        // This in-memory override lasts only until OBS starts. Never save a profile.
        if(original!=bit&&!api.streaming()){
            hadSetting=ob.config_has_user_value(cfg,"AdvOut","RecTracks");
            configChanged=true;ob.config_set_int(cfg,"AdvOut","RecTracks",bit);
        }
        auto sh=ob.obs_get_signal_handler();
        for(auto key:{"source_create","source_load"})ob.signal_handler_connect(sh,key,created,this);
        hooked=true;
        ob.obs_enum_sources(each,this);
        for(int n=1;n<=6;++n){SourceRef s{ob.obs_get_output_source(n)};if(s.p)routeOne(s.p);}
        for(auto& id:allowed){
            SourceRef s{ob.obs_get_source_by_uuid(id.c_str())};
            if(!s.p||!(ob.obs_source_get_audio_mixers(s.p)&bit))return fail("Unable to assign selected audio");
        }
        ui.note=L"Recording on audio track "+std::to_wstring(track);
        return {};
    }
    bool verify(){
        if(!bit)return true;
        restoreConfig();
        if(next>mono())return true;
        next=mono()+500;
        auto enc=ob.obs_output_get_audio_encoder(output,0);
        if(!enc||ob.obs_encoder_get_mixer_index(enc)>=6||bit!=(1u<<ob.obs_encoder_get_mixer_index(enc))||
           ob.obs_output_get_audio_encoder(output,1))return false;
        auto cfg=ob.obs_frontend_get_profile_config();
        if(!cfg||(bit&protectedTracks(cfg)))return false;
        ob.obs_enum_sources(each,this);
        return true;
    }
};
} // namespace rl
