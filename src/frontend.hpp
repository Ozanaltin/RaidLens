// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "studio.hpp"
#include "history.hpp"
namespace rl {
inline bool sameFile(const wstring &a,const wstring &b){
    auto normalize=[](wstring s){std::replace(s.begin(),s.end(),L'/',L'\\');return s;};
    return !a.empty()&&!b.empty() && !_wcsicmp(normalize(a).c_str(),normalize(b).c_str());
}
struct Frontend:Host {
    Settings &prefs;
    Exporter &worker;
    wstring &status;
    std::optional<Job> own;
    Studio studio;
    History history;
    Tracker tracker;
    AudioRoute audio;
    bool split=false;
    bool mixFailure=false;
    string prepare()override{
        mixFailure=false;
        try{auto reason=audio.begin(studio);if(!reason.empty())studio.note=wide(reason);return reason;}
        catch(...){audio.restore();return "Audio setup failed. Review sources.";}
    }
    void cancelStart()override{
        if(own)status=L"Start unconfirmed - check OBS";
        audio.restore();own.reset();
    }
    void close(){history.shutdown();if(audio.bit)audio.restore(false);}
    i64 nextCheck=0;
    Frontend(Settings &s,Exporter &w,wstring &note):prefs(s),worker(w),status(note){}
    bool active()override{
        bool live=api.active();
        if(live&&audio.bit&&!audio.verify())mixFailure=true;
        if(live && own && api.recordOutput && (own->source.empty()||mono()>=nextCheck)){
            nextCheck=mono()+1000;
            OutputRef output{api.recordOutput()};
            auto p=output.path();
            if(!p.empty()){
                if(own->source.empty())own->source=p;
                else if(!sameFile(own->source,p))split=true;
            }
            if(!own->video.width)if(auto enc=output.encoder()){
                auto video=api.video(enc);auto id=api.encoderId(enc);
                own->video={id?id:"",api.width(enc),api.height(enc),video?int(std::round(api.rate(video))):0};
            }
        }
        return live;
    }
    bool outputChanged(bool beforeStop)override{
        // Recheck at the point of stopping, even inside the one-second
        // metadata polling interval. Keep a mismatch for onEnd as well.
        if(beforeStop && own && !split && !own->source.empty() && api.recordOutput){
            OutputRef output{api.recordOutput()};
            if(!sameFile(own->source,output.path()))split=true;
        }
        return own && split;
    }
    bool paused()override{return api.paused && api.paused();}
    bool blocked()override{return legacyRunning();}
    void folderDetected(const wstring& folder){
        if(own&&own->archon&&own->pendingFolder&&own->dir.empty()&&!folder.empty()){
            own->dir=folder;
            own->pendingFolder=false;
        }
    }
    void onBegin(const Event &e)override{
        own.reset();split=false;nextCheck=0;

        own=Job{prefs.archon,prefs.destination(),{},e,{},utc()};
        own->pendingFolder=own->archon&&prefs.automatic&&own->dir.empty();
        status=own->pendingFolder?L"Recording - checking Archon folder":
            own->dir.empty()?L"Recording in OBS":L"Recording to OBS first";
        if(api.log)api.log(300,"[RaidLens] Recording %lld destination: %s",(long long)e.stamp,
            own->archon?(own->pendingFolder?"Archon (detecting)":own->dir.empty()?"Archon (no folder)":"Archon"):
            own->dir.empty()?"OBS only":"custom folder");
    }
    void onEnd(const Event &e)override{
        // The export receives an immutable result. Do not revise the UI
        // from a later log line after the recording has been handed off.
        history.provisional.seal(e.stamp);
        tracker.provisional.seal(e.stamp);
        if(audio.bit){audio.restore();studio.note=mixFailure?L"Mix conflict - check OBS recording":L"OBS audio routing restored";}
        if(!own)return;
        auto j=std::move(*own);own.reset();
        j.pull=e;
        if(split || api.active()){status=L"Output changed - OBS original kept";return;}
        if(auto p=api.last()){
            auto last=wide(p);api.freeMem(p);
            if(!sameFile(j.source,last)){status=L"Path mismatch - OBS original kept";return;}
        }else{status=L"No completed recording path";return;}
        try{
            std::error_code ec;
            auto bytes=fs::file_size(j.source,ec);
            if(ec||!bytes){status=L"Recording missing or empty";return;}
            bool linked=history.onFile(e,j.source);
            if(j.dir.empty()&&!j.pendingFolder){
                if(!linked){status=L"History match uncertain - OBS original kept";return;}
                status=j.archon?L"No Archon folder - OBS original kept":L"Saved in OBS only - no Archon replay";
                if(api.log)api.log(300,"[RaidLens] No export for %lld: %s",(long long)e.stamp,utf8(status).c_str());
                return;
            }
            status=L"Export queued";worker.submit(std::move(j));
        }catch(...){status=L"Export unavailable - OBS original kept";}
    }
    void start()override{api.start();}
    void stop()override{api.stop();}
};
} // namespace rl
