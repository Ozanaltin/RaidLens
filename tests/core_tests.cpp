// SPDX-License-Identifier: GPL-2.0-or-later
// Separate process. No installed profile, device input or network output is opened.
#include "../src/cover.hpp"
#include <cassert>
using namespace rl;
struct TestType{
    C id="rl_test_audio";int type=0;unsigned flags=2;
    C (*name)(P)=[](P){return "RaidLens test tone";};
    P (*create)(P,P)=[](P,P s){return s;};
    void (*destroy)(P)=[](P){};
    char reserved[64]{};
};
struct VideoSetup{ C module="libobs-d3d11";unsigned n=30,d=1,w=640,h=360,ow=640,oh=360,format=2,adapter=0;bool gpu=true;int cs=2,range=1,scale=2;char extra[128]{};};
struct AudioSetup{unsigned rate=48000,layout=2;};
struct Samples{unsigned char* data[8];uint32_t frames;uint64_t time;};
struct Input{const unsigned char* data[8];uint32_t frames=1024,speakers=2,format=8,hz=48000;uint64_t time;};
using Sink=void(*)(P,size_t,Samples*);
static std::atomic<int> peak[6]{};
static void measure(P,size_t idx,Samples* data){
    if(idx>=6||!data->data[0])return;
    auto pcm=(float*)data->data[0];int high=0;for(unsigned i=0;i<data->frames;i++)high=std::max(high,int(std::abs(pcm[i])*1000+0.5f));
    if(high>peak[idx])peak[idx]=high;
}
static P program=nullptr,profile=nullptr;
int wmain(int argc,wchar_t** args){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    assert(argc==2);setbuf(stdout,nullptr);
    fs::path bin(args[1]);auto root=bin.parent_path().parent_path();
    auto dir=fs::absolute(fs::path("build")/uuid());fs::create_directories(dir);fs::current_path(bin);
    SetDllDirectoryW(args[1]);assert(LoadLibraryW(join(args[1],L"obs-frontend-api.dll").c_str()));
    assert(LoadLibraryW(join(args[1],L"Qt6Widgets.dll").c_str()));
    assert(api.resolve()&&ob.resolve());
    auto lib=GetModuleHandleW(L"obs.dll");
#define GET(T,F,...) T (*F)(__VA_ARGS__);assert(symbol(F,lib,#F))
    GET(bool,obs_startup,C,C,P);GET(void,obs_shutdown);GET(bool,obs_wait_for_destroy_queue);GET(void,obs_source_remove,P);GET(bool,obs_reset_audio,P);GET(int,obs_reset_video,P);
    GET(P,obs_scene_create,C);GET(P,obs_scene_get_source,P);GET(void,obs_scene_release,P);
    GET(void,obs_set_output_source,uint32_t,P);GET(void,obs_register_source_s,P,size_t);GET(void,obs_source_output_audio,P,P);
    GET(int,obs_open_module,P*,C,C);GET(bool,obs_init_module,P);GET(uint64_t,os_gettime_ns);
    GET(void,obs_add_raw_audio_callback,size_t,P,Sink,P);GET(void,obs_remove_raw_audio_callback,size_t,Sink,P);
    GET(void,obs_source_set_muted,P,bool);GET(void,obs_source_set_name,P,C);
    GET(void,obs_add_data_path,C);
    GET(void,obs_sceneitem_get_pos,P,V2*);GET(void,obs_sceneitem_get_scale,P,V2*);
    GET(int,config_open_string,P*,C);GET(void,config_close,P);
    auto data=utf8((root/"data"/"libobs").wstring());obs_add_data_path(data.c_str());
    assert(obs_startup("en-US",utf8(dir).c_str(),nullptr));
    AudioSetup a;assert(obs_reset_audio(&a));
    VideoSetup v;int rc=obs_reset_video(&v);assert(rc==0);
    printf("Video init status %d\n",rc);
    TestType type;obs_register_source_s(&type,sizeof(type));
    ob.obs_frontend_get_current_scene_collection=[]()->char*{return nullptr;};
    ob.obs_frontend_get_current_scene=[](){return ob.obs_source_get_ref(program);};
    ob.obs_frontend_save=[](){};
    api.streaming=api.active=ob.obs_frontend_replay_buffer_active=[](){return false;};
    Gdiplus::GdiplusStartupInput in;ULONG_PTR token=0;Gdiplus::GdiplusStartup(&token,&in,nullptr);
    auto scene=obs_scene_create("World of Warcraft"),nested=obs_scene_create("Alerts");
    assert(scene&&nested);program=obs_scene_get_source(scene);
    obs_set_output_source(0,program);
    auto source=[&](C name,P where){auto s=ob.obs_source_create(type.id,name,nullptr,nullptr);assert(s);if(where)assert(ob.obs_scene_add(where,s));return s;};
    P wow=source("Wow",scene),voice=source("Discord",scene),music=source("Music",scene),alert=source("Follower",nested),mic=source("Mic/Aux",nullptr);
    obs_set_output_source(3,mic);
    assert(ob.obs_scene_add(scene,obs_scene_get_source(nested)));
    assert(ob.obs_scene_add(scene,wow));
    Studio ui;ui.init((dir/L"settings.ini").wstring());ui.refresh();
    printf("Scenes %zu, audio %zu\n",ui.info.scenes.size(),ui.info.audio.size());
    assert(ui.info.audio.size()==5&&ui.info.audio.back().global);
    ui.prefs().custom=true;ui.toggle(sid(wow));ui.toggle(sid(voice));assert(ui.allowed().size()==2);
    obs_source_set_name(voice,"Discord renamed");assert(ui.refresh());assert(ui.allowed().size()==2);
    Studio loaded;loaded.init((dir/L"settings.ini").wstring());loaded.refresh();assert(loaded.custom()&&loaded.allowed()==ui.allowed());
    auto sh=ob.obs_get_signal_handler();
    auto old=ob.obs_source_get_audio_mixers(music);
    AudioRoute mix;mix.bit=32;mix.allowed=ui.allowed();
    for(auto key:{"source_create","source_load"})ob.signal_handler_connect(sh,key,AudioRoute::created,&mix);
    mix.hooked=true;ob.obs_enum_sources(AudioRoute::each,&mix);
    P fresh=source("New source",scene);
    assert((ob.obs_source_get_audio_mixers(wow)&32)&&!(ob.obs_source_get_audio_mixers(music)&32));
    assert(!(ob.obs_source_get_audio_mixers(fresh)&32));
    for(auto s:{wow,voice,music,alert,mic,fresh})assert((ob.obs_source_get_audio_mixers(s)&3)==3);
    puts("PASS: source membership, nested audio, global devices, selection persistence, new source excluded.");
    if(!rc){
        obs_add_raw_audio_callback(0,nullptr,measure,nullptr);obs_add_raw_audio_callback(5,nullptr,measure,nullptr);
        auto feed=[&]{
            float samples[1024];Input audio{};audio.data[0]=audio.data[1]=(const unsigned char*)samples;
            for(int i=0;i<70;i++){
                audio.time=os_gettime_ns();
                for(auto s:{wow,voice,music,alert,mic,fresh}){
                    float level=s==wow?0.01f:s==voice?0.02f:0.04f;
                    std::fill(samples,samples+1024,level);obs_source_output_audio(s,&audio);
                }
                if(i==36)peak[0]=peak[5]=0;
                Sleep(21);
            }
            printf("OBS mix peaks (x1000) main %d recording %d\n",int(peak[0]),int(peak[5]));
        };
        feed();assert(peak[0]>peak[5]&&peak[5]>=29&&peak[5]<=31);
        obs_source_set_muted(voice,true);feed();assert(peak[5]>=9&&peak[5]<=11);
        obs_set_output_source(0,obs_scene_get_source(nested));feed();
        assert(peak[5]==0&&peak[0]>=39);
        obs_set_output_source(0,program);obs_source_set_muted(voice,false);feed();
        assert(peak[5]>=29&&peak[5]<=31);
        puts("PASS: switched to excluded scene and back, no unselected audio.");
        obs_remove_raw_audio_callback(0,measure,nullptr);obs_remove_raw_audio_callback(5,measure,nullptr);
        puts("PASS: actual OBS mixer isolation and mute.");
    }
    mix.restore(false);assert(ob.obs_source_get_audio_mixers(music)==old);
    if(!rc){
        auto img=root/"core"/"image-source";P mod=nullptr;
        assert(obs_open_module(&mod,utf8(img/L"image-source.dll").c_str(),utf8(img/L"data").c_str())==0&&obs_init_module(mod));
        auto status=configureCover(ui,false);Sleep(280);ui.refresh();
        printf("Cover %s; visible=%d\n",utf8(status).c_str(),int(ui.info.cover));
        assert(ui.info.cover);
        auto it=getCover(scene);assert(it);
        V2 pos{41,108},size{0.55f,0.55f},actual{},scaled{};
        ob.obs_sceneitem_set_pos(it,&pos);ob.obs_sceneitem_set_scale(it,&size);
        configureCover(ui,true);assert(ui.info.locked);
        obs_set_output_source(0,obs_scene_get_source(nested));Sleep(120);
        assert(!getCover(nested));
        obs_set_output_source(0,program);Sleep(150);
        obs_sceneitem_get_pos(it,&actual);obs_sceneitem_get_scale(it,&scaled);
        assert(ob.obs_sceneitem_visible(it)&&ob.obs_sceneitem_locked(it)&&getCover(scene)==it);
        assert(std::abs(actual.x-pos.x)<1.f&&std::abs(actual.y-pos.y)<1.f);
        assert(std::abs(scaled.x-size.x)<0.01f&&std::abs(scaled.y-size.y)<0.01f);
        puts("PASS: locked transform survived scene switch and rescale.");
        configureCover(ui,false);assert(!ui.info.cover);configureCover(ui,false);assert(ui.info.cover);
        puts("PASS: native OBS cover, visibility, lock and reuse.");
    }
    assert(config_open_string(&profile,"[AdvOut]\nTrackIndex=1\nVodTrackIndex=2\nRecTracks=1\nStreamMultiTrackAudioMixes=1\n")==0);
    assert(availableTrack(AudioRoute::protectedTracks(profile),1)==6);
    assert(!availableTrack(63,1)&&!availableTrack(3,3));
    config_close(profile);
    obs_set_output_source(0,nullptr);obs_set_output_source(3,nullptr);
    Sleep(230);obs_source_remove(program);obs_source_remove(obs_scene_get_source(nested));
    for(auto s:{wow,voice,music,alert,mic,fresh}){obs_source_remove(s);ob.obs_source_release(s);}
    obs_scene_release(scene);obs_scene_release(nested);Sleep(250);obs_wait_for_destroy_queue();obs_shutdown();
    Gdiplus::GdiplusShutdown(token);puts("PASS: core teardown.");
}
