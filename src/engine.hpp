// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>

namespace rl {
using i64 = int64_t;
using std::string;
using std::string_view;
constexpr std::array<int,4> difficulties{17,14,15,16};
struct Rules {
    bool enabled=false, preview=true, keys=false;
    int mask=8, minimum=20, grace=5;
    void normalize(){
        mask &= 15;
        minimum=std::clamp(minimum,2,99);
        grace=std::clamp(grace,0,15);
    }
    bool raid(int d) const{
        for(size_t i=0;i<4;i++) if(difficulties[i]==d) return (mask & (1<<i))!=0;
        return false;
    }
    bool key(int n) const{return keys && n>=minimum;}
};
enum class Kind {Raid, RaidEnd, Key, KeyEnd, Zone, Reset, Death};
struct Event {
    Kind kind;
    i64 stamp=0; // local wall time, milliseconds
    int id=0, difficulty=0, level=0, map=0;
    string name;
    int size=0,result=-1;
    i64 endTime=0,logOffset=0;
    std::wstring logPath;
    i64 durationMs=0;
    bool guile=false,exitedKey=false;
    bool key()const{return kind==Kind::Key;}
    string title() const {return key()?name+" +"+std::to_string(level):name;}
};

// Retail often defers CHALLENGE_MODE_END until the next key is inserted.
// A positive, different map is evidence of departure. Never turn a logger
// reset, disarm, timeout or unknown map into a dungeon result.
inline bool keyDeparture(int map,i64 start,const Event& e){
    return e.kind==Kind::Zone && e.stamp>start && map>0 && e.map>0 && map!=e.map;
}
inline bool leftInstance(const Event& run,const Event& e){
    if(run.map>0 && run.map!=e.map)return true;
    if(run.key())return e.difficulty!=8 && e.difficulty!=23;
    return e.difficulty!=run.difficulty;
}
// A delayed raid result can share the new pull's boss and difficulty.
// Allow two seconds of clock skew. Delivery lag can shorten the reported
// fight relative to the log interval, so check only the upper bound.
// Never apply this to a key, whose official time can include penalties.
inline bool raidClockFits(const Event& end,i64 start){
    constexpr i64 toleranceMs=2000;
    return end.stamp>=start && end.durationMs<=end.stamp-start+toleranceMs;
}
inline bool matchesKeyEnd(const Event& e,int map,int id,int level){
    if(e.kind!=Kind::KeyEnd || e.map<=0 || (e.map!=map && e.map!=id))return false;
    // Only a parsed, explicit reset may stop a live key without its level.
    // Offline review and late success corrections require the exact level.
    return e.level==level || (e.result==0 && e.level==0);
}
// Zone and completion rows can arrive in either order. Keep the identity of
// one provisional exit, never a pointer into the sortable history vector.
struct KeyExit {
    static constexpr i64 window=20000;
    // A previous completion can still be in flight during a restart.
    // Use log time, not delivery time or the penalty-adjusted key clock.
    static bool earlySuccess(const Event& e,i64 start){
        return e.kind==Kind::KeyEnd && e.result==1 && e.stamp>=start && e.stamp-start<=window;
    }
    i64 start=0,at=0;
    int map=0,id=0,level=0;
    void seal(i64 stamp){if(start==stamp)start=0;}
    i64 confirmation(const Event& e,i64 wall){
        if(!start)return 0;
        if(e.kind==Kind::Reset || wall>at+window ||
           (e.stamp>=at && e.kind==Kind::Zone && e.map==map) ||
           (e.stamp>start && std::abs(e.stamp-wall)<=30000 &&
            (e.key() || (e.kind==Kind::Raid &&
             std::find(difficulties.begin(),difficulties.end(),e.difficulty)!=difficulties.end())))){
            start=0;return 0;
        }
        // A delayed reset for the previous key can have level zero. A
        // correction needs a positive match to both the dungeon and level.
        if(e.result!=1 || e.map<=0 || e.level!=level || e.stamp<=start ||
           std::abs(e.stamp-at)>window || !matchesKeyEnd(e,map,id,level))return 0;
        auto stamp=start;start=0;return stamp;
    }
};
inline int number(const string &s){
    int x=-1;
    auto r=std::from_chars(s.data(),s.data()+s.size(),x);
    return r.ec==std::errc() && r.ptr==s.data()+s.size()?x:-1;
}
inline std::vector<string> fields(string_view row){
    std::vector<string> v(1);
    bool quoted=false;
    for(size_t i=0;i<row.size() && v.size()<=10;++i){
        auto c=row[i];
        if(c=='"'){
            if(quoted && i+1<row.size() && row[i+1]=='"'){v.back()+=c; ++i;}
            else quoted=!quoted;
        }else if(!quoted && c==',') v.emplace_back();
        else if(quoted || (c!='\r' && c!='\t' && c!=' ')) v.back()+=c;
    }
    return v;
}
inline i64 timestamp(string_view s){
    int m,d,y,h,n,sec,used=0;
    string t(s);
    if(sscanf(t.c_str(),"%2d/%2d/%4d %2d:%2d:%2d%n",&m,&d,&y,&h,&n,&sec,&used)!=6 ||
       m<1 || m>12 || d<1 || d>31 || y<2000 || y>2100 || h>23 || n>59 || sec>59)return 0;
    std::tm tm{};tm.tm_year=y-1900; tm.tm_mon=m-1;tm.tm_mday=d;
    tm.tm_hour=h;tm.tm_min=n;tm.tm_sec=sec;tm.tm_isdst=-1;
    auto v=std::mktime(&tm);
    if(v<0)return 0;
    int ms=0;
    if(t[used]=='.'){
        for(int factor=100;factor && size_t(++used)<t.size();factor/=10){
            if(t[used]<'0'||t[used]>'9')break;
            ms+=(t[used]-'0')*factor;
        }
    }
    return i64(v)*1000+ms;
}
inline std::optional<Event> parse(string_view row){
    if(row.size()<24 || row.size()>4096)return {};
    if(row.substr(0,3)=="\xEF\xBB\xBF")row.remove_prefix(3);
    auto a=row.find(' '); if(a==row.npos)return {};
    auto b=row.find_first_not_of(" \t",a);
    if(b==row.npos)return {};
    auto c=row.find_first_of(" \t",b);
    if(c==row.npos || c>36)return {};
    auto i=row.find_first_not_of(" \t",c);
    if(i==row.npos)return {};
    auto type=row.substr(i,row.find(',',i)-i);
    Event e{};
    if(type=="UNIT_DIED"){
        if(row.find(",Player-",i)==row.npos)return {};
        e.kind=Kind::Death;
    }
    else if(type=="ENCOUNTER_START")e.kind=Kind::Raid;
    else if(type=="ENCOUNTER_END")e.kind=Kind::RaidEnd;
    else if(type=="CHALLENGE_MODE_START")e.kind=Kind::Key;
    else if(type=="CHALLENGE_MODE_END")e.kind=Kind::KeyEnd;
    else if(type=="ZONE_CHANGE")e.kind=Kind::Zone;
    else if(type=="COMBAT_LOG_VERSION")e.kind=Kind::Reset;
    else return {};
    e.stamp=timestamp(row.substr(0,c)); if(!e.stamp)return {};
    auto f=fields(row.substr(i));
    switch(e.kind){
    case Kind::Raid:case Kind::RaidEnd:
        if(f.size()<5 || (e.id=number(f[1]))<=0 || (e.difficulty=number(f[3]))<0)return {};
        e.size=number(f[4]);
        if(e.kind==Kind::RaidEnd && f.size()>5)e.result=number(f[5]);
        // An omitted clock can use log time. A corrupt or overflowing
        // value must not become an untimed result that bypasses the check.
        if(e.kind==Kind::RaidEnd && f.size()>6){
            e.durationMs=number(f[6]);
            if(e.durationMs<0)return {};
        }
        e.name=f[2]; if(e.kind==Kind::Raid && f.size()>5)e.map=number(f[5]);break;
    case Kind::Key:
        if(f.size()<5 || (e.map=number(f[2]))<=0 || (e.level=number(f[4]))<2)return {};
        e.size=5;e.name=f[1];e.id=number(f[3]);
        for(size_t j=5;j<f.size();j++){
            string affix=f[j];
            if(affix.starts_with("["))affix.erase(0,1);
            if(affix.ends_with("]"))affix.pop_back();
            if(affix=="147")e.guile=true;
        }
        break;
    case Kind::KeyEnd:
        if(f.size()<4 || (e.map=number(f[1]))<0 || (e.level=number(f[3]))<0)return {};
        e.result=number(f[2]);
        // Do not turn a truncated row or invalid clock into a zero-time reset.
        if(e.result==0 && !e.level && (f.size()<5 || number(f[4])!=0))return {};
        if(f.size()>4)e.durationMs=std::max(0,number(f[4]));
        break;
    case Kind::Zone:
        if(f.size()<4 || (e.map=number(f[1]))<0 || (e.difficulty=number(f[3]))<0)return {};
        e.name=f[2];break;
    case Kind::Death:{
        // Retail v22: destination GUID, affiliation flags, and final feign-death flag.
        if(f.size()<9 || !f[5].starts_with("Player-") || f[5].size()>60 ||
           (f.size()>9 && f[9]!="0" && f[9]!="false") || !f[7].starts_with("0x"))return {};
        unsigned flags=0;auto p=f[7].data();
        auto result=std::from_chars(p+2,p+f[7].size(),flags,16);
        if(result.ec!=std::errc()||result.ptr!=p+f[7].size()||!(flags&7))return {};
        e.name=f[5];break;
    }
    default:break;
    }
    // All live consumers (recorder, timer and history) need a definite result.
    if((e.kind==Kind::RaidEnd || e.kind==Kind::KeyEnd) && e.result!=0 && e.result!=1)return {};
    return e;
}

// Feed arbitrary binary chunks. Keep only a small prefix of incomplete rows.
// Large combatant and spell rows are skipped without allocating per line.
struct Decoder {
    string part;
    bool large=false;
    template<class Push> void feed(string_view bytes, Push push){
        while(!bytes.empty()){
            size_t end=bytes.find('\n');
            auto line=bytes.substr(0,end);
            if(part.size()+line.size()>4096)large=true;
            if(end==bytes.npos){if(!large)part.append(line);break;}
            if(!large){
                if(!part.empty()){part.append(line);line=part;}
                auto head=line.substr(0,50);
                if(head.find("ENCOUNTER_")!=head.npos || head.find("CHALLENGE_MODE_")!=head.npos ||
                   head.find(" UNIT_DIED,")!=head.npos || head.find("ZONE_CHANGE,")!=head.npos || head.find("COMBAT_LOG_VERSION,")!=head.npos)
                    if(auto e=parse(line))push(*e);
            }
            part.clear();large=false;bytes.remove_prefix(end+1);
        }
    }
};

// A rotated log can repeat a start within the live freshness window.
// Keep the last observed start beyond the lifetime of a recording, timer
// or history row. A large backwards clock adjustment starts a new window.
struct StartOrder {
    i64 latest=0;
    bool take(const Event& e,i64 wall){
        if(!e.key() && (e.kind!=Kind::Raid ||
           std::find(difficulties.begin(),difficulties.end(),e.difficulty)==difficulties.end()))return false;
        if(e.stamp<wall-30000 || e.stamp>wall+30000)return false;
        if(e.stamp<=latest && latest<=wall+30000)return false;
        latest=e.stamp;
        return true;
    }
};

// Filter once before live events fan out to history, timer and recorder.
// Zone exits, manual stops and rotations can precede the game's key end.
// Observe starts even below the recording threshold. Never alter the log.
struct LiveEventFilter {
    StartOrder starts;
    int map=0,id=0,level=0;
    bool unresolved=false,ambiguousReset=false,repeatedLevel=false;
    bool allow(const Event& e,i64 wall){
        // Protect history before dispatch, including after log rotation.
        if(e.kind==Kind::RaidEnd)return raidClockFits(e,starts.latest);
        if(e.kind==Kind::KeyEnd){
            if(!map || e.stamp<starts.latest || !matchesKeyEnd(e,map,id,level))return true;
            if(repeatedLevel && KeyExit::earlySuccess(e,starts.latest))return false;
            // Repeated zero-level resets cannot tell two runs apart.
            if(!e.level && (ambiguousReset || e.stamp==starts.latest))return false;
            // Keep the identity even after a confirmed end. Its duplicate
            // may arrive during the next run, but a fresh reset is valid.
            unresolved=false;
        }else if(e.key() || e.kind==Kind::Raid){
            auto previous=starts.latest;
            if(!starts.take(e,wall))return true;
            bool same=map>0 && e.key() && previous<e.stamp &&
                      (e.map==map || (e.id>0 && e.id==id));
            ambiguousReset=same && unresolved;
            repeatedLevel=same && e.level==level;
            unresolved=e.key();
            map=e.key()?e.map:0;id=e.id;level=e.level;
        }
        return true;
    }
};

struct Host {
    virtual bool active()=0;
    virtual bool blocked()=0;
    virtual bool outputChanged(bool /*beforeStop*/){return false;}
    virtual bool paused(){return false;}
    virtual string prepare(){return {};}
    virtual void cancelStart(){}
    virtual void onBegin(const Event&){}
    virtual void onEnd(const Event&){}
    virtual void start()=0;
    virtual void stop()=0;
    virtual ~Host()=default;
};

enum class State {Idle,Preview,Starting,Live,Stopping};
struct Engine {
    Host &host;
    // The dock can spend time in setup or OBS calls within a single
    // pulse. Portable replay uses the supplied tick times instead.
    i64 (*readClock)();
    explicit Engine(Host &h,i64 (*clock)()=nullptr):host(h),readClock(clock){}
    Rules rules;
    State state=State::Idle;
    Event current{};
    KeyExit provisional;
    StartOrder starts;
    std::optional<Event> waiting;
    string note="No events yet";
    i64 began=0,due=0,sent=0;
    // Starts only after the frontend confirms our own recording.
    i64 confirmed=0,pauseStart=0,pausedMs=0;
    bool recording()const{return state==State::Live||state==State::Stopping;}
    i64 recordingMs(i64 now)const{
        return recording()?std::max<i64>(0,(pauseStart?pauseStart:now)-confirmed-pausedMs):0;
    }
    int attempts=0;
    bool sawIdle=false;
    // Only the flag crosses threads. Keep finalization on the dock thread.
    std::atomic_bool stopPending{false};
    void notifyStopped(){stopPending=true;}
    void beforeEvents(){
        // Resolve unconfirmed starts at tick, after checking the deadline.
        if(state!=State::Starting)processStopped();
    }
    bool processStopped(){
        if(!stopPending.exchange(false))return false;
        bool owned=recording() || state==State::Starting;
        stopped();
        if(owned && host.active())note="Check OBS: recording still active.";
        return true;
    }
    bool busy()const{return state!=State::Idle;}
    bool accepts(const Event &e)const{
        return rules.enabled && (e.key()?rules.key(e.level):rules.raid(e.difficulty));
    }
    void clear(){confirmed=pauseStart=pausedMs=0;state=State::Idle;due=0;sent=0;attempts=0;sawIdle=false;provisional={};}
    void begin(const Event &e,i64 now){
        if(!accepts(e))return;
        current=e; began=now; due=0;
        if(rules.preview){state=State::Preview;note="Would record: "+e.title();return;}
        if(host.blocked()){note="Skipped: legacy helper enabled";return;}
        if(host.active()){note="Skipped: OBS already recording";return;}
        if(auto reason=host.prepare();!reason.empty()){note=reason;return;}
        // Audio preparation can take time. Do not claim an intervening start.
        if(host.active()){host.cancelStart();note="Skipped: OBS already recording";return;}
        state=State::Starting;
        note="Starting: "+e.title();
        host.onBegin(current);
        // An old stop may have arrived during fallback, cleanup or setup.
        // Clear it before the request, never after a synchronous callback.
        stopPending=false;
        if(host.active()){
            host.cancelStart();clear();note="Skipped: OBS already recording";return;
        }
        if(readClock)began=readClock();
        host.start();
    }
    void finish(i64 now,bool immediate=false){
        if(!busy() || state==State::Stopping)return;
        if(!due || immediate) due=std::max<i64>(1,now+(immediate?0:rules.grace*1000));
    }
    void disarm(i64 now){
        rules.enabled=false; waiting.reset(); finish(now,true);
    }
    void event(const Event &e,i64 now,i64 wall){
        if(!rules.enabled || e.kind==Kind::Death)return;
        if(auto stamp=provisional.confirmation(e,wall);stamp && current.stamp==stamp){
            current.endTime=e.stamp;current.result=1;current.exitedKey=false;
            return; // Keep the original stop request and deadline.
        }
        if(e.kind==Kind::Reset){waiting.reset();finish(now,true);return;}
        if(busy() && e.stamp<current.stamp)return;
        if(e.kind==Kind::Zone){
            // Do not treat zone changes within the same dungeon as a boss end.
            if(waiting && e.stamp>=waiting->stamp && leftInstance(*waiting,e))waiting.reset();
            if(busy() && leftInstance(current,e)){
                if(current.key() && !current.endTime && !due && state!=State::Stopping &&
                   keyDeparture(current.map,current.stamp,e)){
                    current.endTime=e.stamp;current.result=0;current.exitedKey=true;
                    provisional={current.stamp,e.stamp,current.map,current.id,current.level};
                }
                finish(now,true);
            }
            return;
        }
        if(e.kind==Kind::RaidEnd || e.kind==Kind::KeyEnd){
            auto ends=[&](const Event &a){
                // Only the newest start can accept a result. The previous
                // video may still be stopping even after waiting is cleared.
                if(a.stamp!=starts.latest || e.stamp<a.stamp)return false;
                if(a.key())return matchesKeyEnd(e,a.map,a.id,a.level);
                return e.kind==Kind::RaidEnd && e.id==a.id && e.difficulty==a.difficulty &&
                       raidClockFits(e,a.stamp);
            };
            if(waiting && ends(*waiting))waiting.reset();
            if(busy() && ends(current)){
                if(!current.endTime){
                    current.endTime=e.stamp;current.result=e.result;current.exitedKey=false;
                }
                finish(now);
            }
            return;
        }
        if(busy() && e.stamp<=current.stamp)return;
        if(waiting && e.stamp<=waiting->stamp)return;
        // Consume even skipped and queued starts before checking OBS ownership.
        if(!starts.take(e,wall))return;
        waiting.reset();
        if(busy())finish(now,true);
        if(!accepts(e)){note="Skipped: "+e.title();return;}
        if(busy())waiting=e;else begin(e,now);
    }
    // The frontend notifies us even if a recording is stopped and another
    // one is started manually between timer ticks.
    void stopped(){
        if(state==State::Live || state==State::Stopping || state==State::Starting){
            host.onEnd(current);
            note=(state==State::Stopping?"Finished: ":"OBS stopped: ")+current.title();clear();
        }
    }
    void checkOutput(i64 now,bool stop){
        // OBS may have switched files between polls, without a stopped
        // callback yet. A split and a manual takeover are both ambiguous.
        if(host.outputChanged(stop)){
            stopped();
            note="Check OBS: recording path changed.";
        }else if(stop){
            // A manual restart can reuse the path while we check it.
            // Give a stop notification priority over every stop or retry.
            if(processStopped())return;
            state=State::Stopping;sent=now;++attempts;host.stop();
            if(state==State::Stopping)sawIdle=!host.active();
        }
    }
    void tick(i64 now,i64 wall,i64 lastData){
        if(state==State::Starting){
            if(readClock)now=readClock();
            // Late activity cannot prove which request started the file.
            // Do not issue a second request that could claim it either.
            if(now-began>=8000){
                waiting.reset();clear();host.cancelStart();
                note="Start timed out. Check OBS.";
                return;
            }
        }
        // The dock may have drained a batch of log events since its poll.
        processStopped();
        if(state==State::Starting && host.active()){
            confirmed=now;pauseStart=pausedMs=0;state=State::Live;note="Recording: "+current.title();
        }
        if(state==State::Live && !host.active())stopped();
        if(state==State::Live){
            bool pause=host.paused();
            if(pause&&!pauseStart)pauseStart=now;
            if(!pause&&pauseStart){pausedMs+=now-pauseStart;pauseStart=0;}
        }
        if(busy() && !due && (now-lastData>420000 || now-began>(current.key()?10800000:1800000)))
            finish(now,true);
        if(state==State::Preview && due && now>=due){note="Preview ended: "+current.title();clear();}
        if(state==State::Live)checkOutput(now,due && now>=due);
        else if(state==State::Stopping){
            // Wait for the callback, but never reclaim a recording after
            // observing idle, even if OBS reuses the very same filename.
            if(sawIdle || !host.active()){
                sawIdle=true;
                if(now-sent>=500)stopped();
            }else{
                bool overdue=now-sent>=6000;
                if(overdue && attempts>=3)note="Check OBS: stop unconfirmed";
                checkOutput(now,overdue && attempts<3);
            }
        }
        if(!busy() && waiting){
            Event e=*waiting;waiting.reset();
            if(wall-e.stamp<=30000)begin(e,now);
        }
    }
};
} // namespace rl
