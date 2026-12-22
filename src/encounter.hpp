// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "engine.hpp"
namespace rl {
// Retail Midnight S2. Keyed by Challenge Mode ID, with instance ID as a
// fallback for incomplete log rows. Avoid fabricating limits for new dungeons.
inline int limitSeconds(int challenge,int instance){
    struct Entry {int challenge,instance,minutes;};
    static constexpr Entry table[]={
        {249,1762,33},{250,1877,32},{399,2521,28},{587,2813,34},
        {584,2859,30},{586,2825,32},{585,2923,30},{588,2993,30}};
    for(auto &d:table)
        if((challenge==d.challenge && (!instance || instance==d.instance)) ||
           (challenge<=0 && instance==d.instance))return 60*d.minutes;
    return 0;
}
inline int penaltySeconds(int level,bool guile){
    if(guile || level>=12)return 15;
    return level>=6?5:0;
}
inline const char* tierName(int d){
    switch(d){
    case 17:return "LFR";case 14:return "Normal";case 15:return "Heroic";case 16:return "Mythic";
    default:return "";
    }
}
inline std::wstring clockText(i64 seconds){
    seconds=std::max<i64>(0,seconds);
    wchar_t out[32];swprintf(out,32,L"%02lld:%02lld",(long long)(seconds/60),(long long)(seconds%60));
    return out;
}
struct Encounter {
    // Observed log-to-running-clock offset in Retail 12.1.7. This is an estimate.
    static constexpr i64 lead=8000,linger=KeyExit::window;
    Event pull{};
    string raid;
    i64 startTick=0,doneAt=0,frozenMs=0;
    bool present=false,finished=false,official=false;
    string result;
    int deaths=0,penalty=0,limit=0;
    std::vector<std::pair<string,i64>> lastDeaths;
    bool active()const{return present && !finished;}
    bool key()const{return pull.key();}
    i64 elapsed(i64 now)const{
        if(finished)return frozenMs;
        return std::max<i64>(0,now-startTick-(key()?lead:0))+i64(penalty)*1000;
    }
    bool overtime(i64 now)const{return limit && elapsed(now)>1000LL*limit;}
    void start(const Event& e,i64 now,i64 wall,const string &zone){
        *this=Encounter{};
        pull=e;present=true;startTick=now-std::max<i64>(0,wall-e.stamp);
        if(key())limit=limitSeconds(e.id,e.map);
        else raid=e.map==3004?"The Venomous Abyss":zone.empty()?"Raid":zone;
    }
    void finish(i64 now,string outcome,i64 duration=0){
        if(!active())return;
        official=duration>0;
        frozenMs=official?duration:elapsed(now);
        result=std::move(outcome);finished=true;doneAt=now;
    }
    bool death(const Event &e){
        if(!active() || !key() || e.stamp<pull.stamp || e.name.empty())return false;
        auto prev=std::find_if(lastDeaths.begin(),lastDeaths.end(),[&](auto &p){return p.first==e.name;});
        if(prev!=lastDeaths.end()){
            if(e.stamp-prev->second<1000)return false;
            prev->second=e.stamp;
        }else{
            if(lastDeaths.size()>=5)return false;
            lastDeaths.emplace_back(e.name,e.stamp);
        }
        ++deaths;penalty+=penaltySeconds(pull.level,pull.guile);return true;
    }
};
struct Tracker {
    Encounter live;
    KeyExit provisional;
    int zoneId=0;
    string zone;
    void event(const Event &e,i64 now,i64 wall){
        auto corrected=provisional.confirmation(e,wall);
        if(e.kind==Kind::Reset){
            zoneId=0;zone.clear();live.finish(now,"Log reset");return;
        }
        if(live.present && e.stamp<live.pull.stamp)return;
        if(e.kind==Kind::Zone){
            if(zoneId!=e.map)zone.clear();
            zoneId=e.map;
            if(!e.name.empty() && e.name!="UNKNOWN AREA" && zone.empty())zone=e.name;
            if(live.active() && leftInstance(live.pull,e)){
                auto& k=live.pull;
                if(k.key() && keyDeparture(k.map,k.stamp,e))
                    provisional={k.stamp,e.stamp,k.map,k.id,k.level};
                live.finish(now,"Left instance");
            }
            return;
        }
        if(e.kind==Kind::Death){live.death(e);return;}
        if(e.kind==Kind::Raid || e.kind==Kind::Key){
            if(e.kind==Kind::Raid && !*tierName(e.difficulty))return;
            if(e.stamp<wall-30000 || e.stamp>wall+30000)return;
            if(live.present && e.stamp<=live.pull.stamp)return;
            live.start(e,now,wall,zoneId==e.map?zone:"");return;
        }
        if(corrected && live.present && live.pull.stamp==corrected)live.finished=false;
        if(!live.active())return;
        if(e.kind==Kind::RaidEnd && !live.key() && e.id==live.pull.id && e.difficulty==live.pull.difficulty)
            live.finish(now,e.result==1?"Kill":e.result==0?"Wipe":"Ended",
                        e.durationMs>0?e.durationMs:e.stamp-live.pull.stamp);
        if(live.key() && matchesKeyEnd(e,live.pull.map,live.pull.id,live.pull.level)){
            bool complete=e.result==1;
            string label=complete?"Complete":"Ended";
            if(complete && e.durationMs>0 && live.limit)label=e.durationMs>1000LL*live.limit?"Overtime":"In time";
            live.finish(now,label,complete?e.durationMs:0);
        }
    }
    void tick(i64 now,i64 lastData){
        if(live.active() && (now-lastData>420000 || now-live.startTick>(live.key()?10800000:1800000)))
            live.finish(now,"Signal lost");
        if(live.finished && now-live.doneAt>=Encounter::linger){live={};provisional={};}
    }
};
// A demo never sends a combat event to the engine, touches a log, or changes settings.
struct Demo {
    Encounter example;
    i64 began=0;
    void toggle(bool key,i64 now){
        if(example.present && example.key()==key){example={};return;}
        began=now;
        Event e=key?Event{Kind::Key,1,587,0,20,2813,"Murder Row"}:
                    Event{Kind::Raid,1,3492,16,0,3004,"Ula'tek"};
        example.start(e,now,1,"");
        example.startTick-=key?814000+Encounter::lead:277000;
    }
    void tick(i64 now){
        if(!example.present)return;
        if(now-began>=60000){example={};return;}
        if(example.key()&&now-began>=5000&&!example.deaths)
            example.death(Event{Kind::Death,5001,0,0,0,0,"Player-Demo"});
    }
};
} // namespace rl
