// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/encounter.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
using namespace rl;
struct Sim:Host {
    bool recording=false,locked=false,fail=false,hang=false;
    int starts=0,stops=0;
    Event saved{};
    void onEnd(const Event& e)override{saved=e;}
    bool active()override{return recording;}
    bool blocked()override{return locked;}
    void start()override{assert(!recording);++starts;if(!fail)recording=true;}
    void stop()override{assert(recording);++stops;if(!hang)recording=false;}
};
const string date="12/10/2026 22:06:12.4863  ";
struct Rig {
    Sim obs;
    Engine engine{obs};
    LiveEventFilter filter;
    i64 now=timestamp(date),last=now;
    Rig(){engine.rules={true,false,false,8,20,5};}
    void tick(i64 ms=0){now+=ms;engine.tick(now,now,last);}
    bool line(string text,i64 delay=1000,i64 age=0){
        auto e=parse(date+text);assert(e);last=now+=delay;
        e->stamp=now-age;
        bool allowed=filter.allow(*e,now);
        if(allowed)engine.event(*e,now,now);
        tick();return allowed;
    }
};
const string raid="ENCOUNTER_START,3492,\"Ula'tek\",16,20,3004";
const string endRaid="ENCOUNTER_END,3492,\"Ula'tek\",16,20,0,1000";
const string key="CHALLENGE_MODE_START,\"Murder Row\",2813,587,20,[10,9,147]";
const string endKey="CHALLENGE_MODE_END,2813,0,0,0,0";
// A damaged but newline-terminated end must not cut the video, freeze
// the clock or discard a second start awaiting the OBS stopped callback.
void weakEnds(){
    auto check=[](const string& start,const string& bad,const string& good){
        Rig live,queued;
        live.engine.rules.keys=queued.engine.rules.keys=true;
        live.line(start);
        Tracker timer;
        timer.event(live.engine.current,live.now,live.now);
        queued.line(raid);queued.line(start);
        assert(queued.engine.waiting && queued.engine.state==State::Stopping);

        Decoder decoder;
        decoder.feed(date+bad+"\r\n",[&](Event e){
            e.stamp=live.now+1000;
            timer.event(e,e.stamp,e.stamp);
            live.engine.event(e,e.stamp,e.stamp);
            e.stamp=queued.now+1000;
            queued.engine.event(e,e.stamp,e.stamp);
        });
        live.tick(10000);
        assert(live.obs.recording && !live.obs.stops && !live.engine.due);
        assert(!live.engine.current.endTime && timer.live.active());
        assert(queued.engine.waiting);
        queued.engine.stopped();queued.tick(1100);
        assert(queued.obs.starts==2 && queued.obs.recording);

        live.line(good);
        auto end=parse(date+good);assert(end);end->stamp=live.now;
        timer.event(*end,live.now,live.now);
        assert(timer.live.result==(end->kind==Kind::KeyEnd?"In time":"Kill"));
        assert(live.engine.current.result==1 && live.engine.current.endTime==live.now);
        live.tick(4999);assert(live.obs.recording);
        live.tick(1);assert(live.obs.stops==1 && !live.obs.recording);
    };
    for(auto suffix:{"",",",",bad",",2",",9,12000",",1,",",0,bad",",1,-1",",0,2147483648"})
        check(raid,string("ENCOUNTER_END,3492,\"Test\",16,20")+suffix,
              "ENCOUNTER_END,3492,\"Test\",16,20,1,11000");
    for(auto fields:{"2813","2813,0","2813,1","2813,0,","2813,0,0","2813,0,0,bad",
                     "2813,0,0,1000","2813,0,bad,0","2813,0,19,0","2813,1,-1,3000",
                     "2813,1,bad,3000","2813,1,0,3000","2813,9,20,3000","2813,,20",
                     "0,1,20,3000","0,0,0,0","2813,1,19,3000","9999,1,20,3000"})
        check(key,string("CHALLENGE_MODE_END,")+fields,"CHALLENGE_MODE_END,587,1,20,3000");
    puts("PASS: invalid or unrelated ends leave recording, timer and queued starts intact.");
}
// The watcher can read an overlapping start again while it is still fresh.
// Stopping, skipping or losing a queued start must not make it new again.
void repeatedStarts(){
    for(const auto& start:{raid,key}){
        const string end=start==raid?endRaid:"CHALLENGE_MODE_END,587,1,20,1000";
        auto replay=[&](Rig& r,i64 stamp){
            assert(!r.engine.busy() && !r.engine.waiting && !r.obs.recording);
            int starts=r.obs.starts,stops=r.obs.stops;
            r.line(start,0,r.now-stamp);
            assert(!r.engine.busy() && !r.engine.waiting);
            assert(r.obs.starts==starts && r.obs.stops==stops);
            r.line(start,1); // A real repull, even one millisecond later.
            assert(r.obs.starts==starts+1 && r.obs.recording);
        };
        {Rig r;r.engine.rules.keys=true;r.line(start);
         r.obs.recording=false;r.engine.stopped();replay(r,r.now);}
        {Rig r;r.engine.rules.keys=true;r.line(start);auto stamp=r.now;
         r.engine.event(Event{Kind::Reset},r.now,r.now);r.tick();r.engine.stopped();
         assert(r.obs.stops==1);r.tick(30000);replay(r,stamp);}
        {Rig r;r.engine.rules.keys=true;r.line(start);auto stamp=r.now;
         r.line(end);r.tick(5000);r.engine.stopped();replay(r,stamp);}
        {Rig r;r.engine.rules.keys=true;r.obs.recording=true;r.line(start);
         assert(!r.obs.starts && !r.obs.stops);r.obs.recording=false;replay(r,r.now);}
        {Rig r;r.engine.rules.keys=true;r.obs.fail=true;r.line(start);auto stamp=r.now;
         r.tick(8000);r.obs.fail=false;replay(r,stamp);}
        {Rig r;r.engine.rules.keys=true;r.line(raid);r.line(start);auto stamp=r.now;
         assert(r.engine.waiting);r.line(end);assert(!r.engine.waiting);replay(r,stamp);}

        Tracker timer;
        auto pull=*parse(date+start),done=*parse(date+end);
        done.stamp+=1000;
        timer.event(pull,0,pull.stamp);timer.event(done,1000,done.stamp);
        assert(timer.live.finished);
        timer.tick(1000+Encounter::linger,1000+Encounter::linger);assert(!timer.live.present);
        timer.event(pull,22000,pull.stamp+22000);assert(!timer.live.present);
        pull.stamp+=22001;timer.event(pull,22001,pull.stamp);assert(timer.live.active());
    }
    // Changing rules must not backfill an earlier skip or an older overlap.
    {Rig r;r.engine.rules.keys=true;
     const string low="CHALLENGE_MODE_START,\"Test\",2813,587,19";
     r.line(low);r.engine.rules.minimum=19;r.line(low,0);r.line(raid,0,1);
     assert(!r.obs.starts);r.line(low,1);assert(r.obs.starts==1);}
    // A non-raid boss or out-of-window row cannot block a valid start.
    {Rig r;r.line("ENCOUNTER_START,1,\"Test\",8,5,2813");
     r.line(raid,0,-30001);r.line(raid,0);assert(r.obs.starts==1);}
    // Recover after a backwards wall-clock step while OBS is idle.
    {Rig r;r.line(raid);r.obs.recording=false;r.engine.stopped();
     auto e=*parse(date+raid);e.stamp=r.now-3600000;
     r.engine.event(e,r.now+1,e.stamp);assert(r.obs.starts==2);}
    puts("PASS: replayed starts after stop, rotation, completion, skip, failure, queue cancellation and timer expiry.");
}
// A previous key may still owe an end even after its recording stopped.
// Drive the timer and recorder with the same rows, including filtered keys.
void keyRestarts(){
    const string low="CHALLENGE_MODE_START,\"Test\",2813,587,19";
    const string other="CHALLENGE_MODE_START,\"Other\",2859,584,19";
    const string success="CHALLENGE_MODE_END,587,1,20,60000";
    const string exit="ZONE_CHANGE,2694,\"Outside\",0";
    for(auto first:{key,low}){
        Rig r;r.engine.rules.keys=true;
        Tracker timer;
        auto send=[&](const string& line,i64 ms=1000){
            if(!r.line(line,ms))return;
            auto e=*parse(date+line);e.stamp=r.now;
            timer.event(e,r.now,r.now);
        };
        send(first);send(exit,300000);
        if(first==key)r.engine.stopped();
        assert(!r.obs.recording && timer.live.finished);
        send(key);auto start=r.now;
        send(endKey,0);send("CHALLENGE_MODE_END,587,0,0,0",100);
        r.tick(6000);
        assert(r.obs.recording && !r.engine.due && !r.engine.current.endTime);
        assert(timer.live.active() && timer.live.pull.stamp==start);
        send(success,61900);
        assert(timer.live.official && timer.live.frozenMs==60000);
        assert(r.engine.current.result==1 && r.engine.current.endTime==start+68000);
        r.tick(4999);assert(r.obs.recording);
        r.tick(1);assert(!r.obs.recording && r.obs.starts==r.obs.stops);
    }
    // OBS has yet to acknowledge the first stop. A weak end must affect
    // neither attempt. A level-specific end belongs only to the new one.
    for(bool finishQueued:{false,true}){
        Rig r;r.engine.rules.keys=true;
        r.line(key);r.line(key,60000);r.line(endKey,1);
        assert(r.engine.waiting && !r.engine.current.endTime);
        if(finishQueued){
            r.line("CHALLENGE_MODE_END,587,0,20,0",100);
            assert(!r.engine.waiting && !r.engine.current.endTime);
        }
        r.engine.stopped();r.tick();
        assert(r.obs.recording==!finishQueued);
        if(!finishQueued){
            r.line(endKey);r.tick(6000);assert(r.obs.recording);
            r.line(exit);assert(!r.obs.recording && r.engine.current.exitedKey);
        }
    }
    // A different dungeon or a resolved predecessor leaves a real reset usable.
    for(auto first:{other,low}){
        Rig r;r.engine.rules.keys=true;r.line(first);
        if(first==low)r.line("CHALLENGE_MODE_END,2813,1,19,60000",68000);
        r.line(key);r.line(endKey);r.tick(5000);
        assert(r.obs.starts==1 && r.obs.stops==1 && r.engine.current.result==0);
    }
    puts("PASS: same-dungeon delayed resets, queued handoff and confirmed key ends.");
}
// A success from the previous +20 may arrive after another +20 starts.
// Use event stamps even if the watcher delivers the row much later.
void delayedSuccess(){
    const string stale="CHALLENGE_MODE_END,2813,1,20,288450";
    const string done="CHALLENGE_MODE_END,587,1,20,90000";
    for(bool resolved:{false,true}){
        Rig r;r.engine.rules.keys=true;
        Tracker timer;
        auto send=[&](const string& row,i64 ms,i64 age=0){
            if(!r.line(row,ms,age))return;
            auto e=*parse(date+row);e.stamp=r.now-age;
            timer.event(e,r.now,r.now);
        };
        send(key,0);
        if(resolved)send(stale,296450);
        send("ZONE_CHANGE,2694,Outside,0",resolved?10:296443);
        r.engine.stopped();
        send(key,500);
        auto start=r.now;
        send(stale,0);
        send("CHALLENGE_MODE_END,587,1,20,0",100);
        send(stale,19900);
        send(stale,5001,24901);
        assert(r.obs.recording && r.obs.stops==1 && !r.engine.due);
        assert(!r.engine.current.endTime && timer.live.active());
        // Two penalties can make official time longer than wall time.
        send(done,42999);
        assert(timer.live.official && timer.live.frozenMs==90000);
        assert(r.engine.current.result==1 && r.engine.current.endTime==start+68000);
        r.tick(4999);assert(r.obs.recording);
        r.tick(1);assert(!r.obs.recording && r.obs.stops==2);
    }
    Rig r;r.engine.rules.keys=true;
    r.line(key);r.line(key,296450);
    r.line(stale,100);r.line(endKey,100);
    assert(r.engine.waiting && !r.engine.current.endTime);
    r.engine.stopped();r.tick();
    assert(r.obs.recording && r.obs.starts==2 && !r.engine.due);
    r.line("CHALLENGE_MODE_END,587,0,20,0",100);
    assert(r.engine.current.result==0 && r.engine.due);
    puts("PASS: late successes leave restarted and queued keys intact, including after a confirmed end.");
}
// OBS may still owe the first stopped callback when a second pull of
// the same boss starts and ends in a single watcher batch.
void raidHandoff(){
    const string kill="ENCOUNTER_END,3492,\"Test\",16,20,1,100";
    const string exit="ZONE_CHANGE,2694,\"Outside\",0";
    for(bool knownWipe:{false,true}){
        for(bool oneBatch:{false,true}){
            Rig r;r.line(raid);
            auto first=r.now;
            if(knownWipe)r.line(endRaid,3004);
            auto repull=*parse(date+raid);repull.stamp=++r.now;
            auto end=*parse(date+kill);end.stamp=r.now+100;
            if(oneBatch)r.now=end.stamp;
            r.engine.event(repull,r.now,r.now);
            if(!oneBatch)r.tick(100);
            assert(r.engine.waiting);
            r.engine.event(end,r.now,r.now);
            assert(!r.engine.waiting);
            r.engine.event(end,r.now,r.now); // duplicate after cancellation
            r.tick();
            assert(r.engine.state==State::Stopping);
            r.engine.stopped();r.tick();
            assert(r.obs.starts==1 && r.obs.stops==1 && !r.engine.busy());
            const auto& saved=r.obs.saved;
            assert(saved.stamp==first && saved.result==(knownWipe?0:-1));
            assert(saved.endTime==(knownWipe?first+3004:0));
        }
    }
    // An out-of-order exit or end from before the repull cannot cancel
    // the new recording. A current exit still cancels an unstarted pull.
    for(bool leave:{false,true}){
        Rig r;r.line(raid);r.line(raid,60000);
        auto second=r.now;
        r.line(exit,10,11);r.line(endRaid,10,21);
        assert(r.engine.waiting && !r.engine.current.endTime);
        if(leave)r.line(exit,10);
        r.engine.stopped();r.tick();
        assert(!r.obs.saved.endTime && r.obs.saved.result==-1);
        assert(r.obs.recording==!leave);
        if(!leave){
            assert(r.engine.current.stamp==second);
            r.line(kill,80);r.tick(4999);assert(r.obs.recording);
            r.tick(1);r.engine.stopped();
            assert(r.obs.starts==2 && r.obs.stops==2);
            assert(r.obs.saved.stamp==second && r.obs.saved.result==1);
            assert(r.obs.saved.endTime==second+100);
        }
    }
    puts("PASS: queued raid results, duplicate ends and stale exits stay with the correct pull.");
}
// A previous result can be stamped after the next start. It must not
// cancel the queued clip or cut short an already recording repull.
void delayedRaidEnd(){
    for(int result:{0,1}){
        Rig r;
        r.line(raid);r.line(raid,60000);
        auto second=r.now;
        auto stale=*parse(date+endRaid);
        stale.stamp=second+100;stale.durationMs=60000;stale.result=result;
        assert(r.engine.waiting);
        auto pull=*r.engine.waiting;
        Tracker timer;
        timer.event(pull,second,second);
        // Simulate delayed delivery. Wall time alone would admit the row.
        auto late=second+61000;
        assert(!r.filter.allow(stale,late));
        // Also check consumers directly, without the watcher.
        timer.event(stale,late,late);
        assert(timer.live.active());
        r.engine.event(stale,second+100,second+100);
        assert(r.engine.waiting && !r.engine.current.endTime);
        r.engine.stopped();r.tick(100);
        assert(r.obs.saved.result==-1 && r.obs.starts==2);
        r.engine.event(stale,r.now,r.now);
        r.tick(5000);
        assert(r.obs.recording && !r.engine.due && !r.engine.current.endTime);

        auto good=stale;good.stamp=second+11000;good.durationMs=11000;
        good.result=1-result;
        assert(r.filter.allow(good,late));
        timer.event(good,late,late);
        assert(timer.live.frozenMs==11000 && timer.live.result==(result?"Wipe":"Kill"));
        r.tick(5900);r.engine.event(good,r.now,r.now);
        r.tick(4999);assert(r.obs.recording);
        r.tick(1);r.engine.stopped();
        assert(r.obs.stops==2 && r.obs.saved.stamp==second);
        assert(r.obs.saved.result==good.result && r.obs.saved.endTime==good.stamp);
    }
    puts("PASS: delayed raid clocks cannot close queued or live repulls.");
}
// A stopped callback can lag behind a replacement recording. A queued
// pull must also respect the manual recording during this handoff.
void recordingOwnership(){
    struct Setup:Sim {
        int cancels=0;
        string prepare()override{recording=true;return {};}
        void cancelStart()override{++cancels;}
    } setup;
    Engine e{setup};e.rules={true,false,false,8,20,5};
    auto pull=parse(date+raid);assert(pull);
    e.event(*pull,1,pull->stamp);e.tick(9000,pull->stamp,9000);
    assert(!e.busy() && setup.recording && setup.cancels==1 && !setup.starts && !setup.stops);

    for(int retry:{0,1,2})for(bool queued:{false,true})for(int lag:{0,125,499}){
        Rig r;r.obs.hang=retry || lag;
        r.line(raid);auto stamp=r.engine.current.stamp;
        if(queued)r.line(raid);
        else{r.line(endRaid);r.tick(5000);}
        for(int i=1;i<=retry;++i){
            r.obs.hang=i<retry || lag;
            r.tick(6000);
        }
        if(lag){r.obs.recording=false;r.tick(lag);}
        r.obs.recording=true; // New manual file, possibly with the same path.
        r.tick(500-lag-1);assert(r.engine.state==State::Stopping);
        r.tick(1);assert(!r.engine.busy() && !r.engine.waiting);
        r.tick(18000);r.engine.stopped(); // Late notification.
        assert(r.obs.recording && r.obs.stops==retry+1 && r.obs.starts==1);
        assert(r.obs.saved.stamp==stamp && r.obs.saved.result==(queued?-1:0));
        r.obs.recording=false;r.obs.hang=true;
        r.line(raid);r.line(endRaid);r.tick(5000);r.tick(6000);
        assert(r.obs.starts==2 && r.obs.stops==retry+3); // New pull can retry.
    }

    struct Output:Sim {
        bool changed=false;
        int checks=0,ends=0;
        bool outputChanged(bool beforeStop)override{
            if(beforeStop)++checks;
            return changed && beforeStop;
        }
        void onEnd(const Event&)override{++ends;}
    };
    for(int previousStops:{0,1,2}){
        Output obs;obs.hang=true;
        Engine engine{obs};engine.rules=e.rules;
        engine.event(*pull,1,pull->stamp);engine.tick(1,pull->stamp,1);
        engine.disarm(2);
        for(int i=0;i<previousStops;++i)engine.tick(2+i*6000,pull->stamp,2);
        obs.changed=true; // Between the last metadata poll and the stop.
        engine.tick(2+previousStops*6000,pull->stamp,2);
        assert(!engine.busy() && obs.recording && obs.stops==previousStops);
        engine.stopped();
        assert(obs.ends==1 && obs.checks==previousStops+1);
    }
    puts("PASS: manual starts during setup, output changes, idle gaps and delayed stop callbacks.");
}
// Inject notifications at precise points within a single dock pulse.
// A stop queued before the new request belongs to an older recording.
// A stop from inside start() or later must still protect manual output.
void stopNotifications(){
    enum Phase {Cleanup,Setup,Begin,Manual,Request,FirstStop,Retry};
    struct Recorder:Sim {
        Engine engine{*this};
        Phase phase;
        int ends=0,cancels=0;
        explicit Recorder(Phase p):phase(p){engine.rules={true,false,true,15,20,0};}
        void notify(){engine.notifyStopped();engine.notifyStopped();}
        void onEnd(const Event& e)override{
            Sim::onEnd(e);
            if(++ends==1 && phase==Cleanup)notify();
        }
        string prepare()override{if(starts==1 && phase==Setup)notify();return {};}
        void onBegin(const Event&)override{
            if(starts==1 && (phase==Begin || phase==Manual)){
                notify();recording=phase==Manual;
            }
        }
        void cancelStart()override{++cancels;}
        void start()override{Sim::start();if(starts==2 && phase==Request)notify();}
        bool outputChanged(bool stopping)override{
            // The replacement looks identical, even on the final path check.
            if(stopping && starts==2 && ((phase==FirstStop && stops==1) ||
               (phase==Retry && stops==2)))notify();
            return false;
        }
    };
    for(auto phase:{Cleanup,Setup,Begin,Manual,Request,FirstStop,Retry}){
        Recorder obs(phase);
        auto& engine=obs.engine;
        auto first=*parse(date+raid),second=*parse(date+key);
        auto end=*parse(date+"CHALLENGE_MODE_END,587,1,20,60000");
        second.stamp+=1000;end.stamp=second.stamp+68000;
        auto pulse=[&](i64 now){engine.beforeEvents();engine.tick(now,now,now);};
        engine.event(first,first.stamp,first.stamp);pulse(first.stamp);
        engine.event(second,second.stamp,second.stamp);pulse(second.stamp);
        assert(engine.waiting && obs.stops==1 && !obs.recording);
        pulse(second.stamp+500); // No callback yet. Fall back and try the queued start.
        pulse(second.stamp+625);
        if(phase==Manual){
            assert(obs.cancels==1 && obs.starts==1 && obs.ends==1 && !engine.busy() && obs.recording);
            continue;
        }
        assert(obs.starts==2 && obs.recording);
        if(phase!=Request)assert(engine.state==State::Live && obs.ends==1 && obs.saved.stamp==first.stamp);
        obs.hang=phase==Retry;
        engine.event(end,end.stamp,end.stamp);pulse(end.stamp);
        obs.hang=false;pulse(end.stamp+6000);
        assert(!engine.busy() && obs.ends==2 && obs.saved.stamp==second.stamp);
        if(phase==Request || phase==FirstStop || phase==Retry){
            assert(obs.recording && obs.stops==(phase==Retry?2:1));
            assert(engine.note=="Check OBS: recording still active.");
        }else{
            assert(!obs.recording && obs.stops==2 && obs.saved.result==1 && obs.saved.endTime==end.stamp);
        }
    }
    puts("PASS: queued stop notifications, new recording requests and manual restarts.");
}
// A failed request has no output identity. At the deadline OBS could
// be showing a manual recording or a very late automatic start.
void startTimeout(){
    struct Delayed:Sim {
        int cancels=0,ends=0;
        void start()override{assert(!recording);++starts;}
        void cancelStart()override{++cancels;}
        void onEnd(const Event& e)override{Sim::onEnd(e);++ends;}
    };
    for(int delay:{7999,8000,8125})for(bool queued:{false,true})
    for(bool active:{false,true})for(bool pending:{false,true}){
        Delayed obs;
        Engine engine{obs};engine.rules={true,false,true,15,20,0};
        auto first=*parse(date+raid),second=*parse(date+key),end=*parse(date+endRaid);
        second.stamp+=1000;end.stamp+=1000;
        auto pulse=[&](i64 ms){
            engine.beforeEvents();
            engine.tick(ms,first.stamp+ms,ms);
        };
        engine.event(first,0,first.stamp);pulse(0);
        engine.event(queued?second:end,1000,second.stamp);pulse(7998);
        assert(engine.state==State::Starting && bool(engine.waiting)==queued);
        obs.recording=active;
        if(pending)engine.notifyStopped();
        pulse(delay);
        if(delay<8000 && pending){
            // A timely stop still releases an idle recorder for the queued key.
            bool next=queued && !active;
            assert(obs.ends==1 && !obs.cancels && !obs.stops && obs.recording==active);
            assert(obs.starts==1+int(next) && engine.state==(next?State::Starting:State::Idle));
            continue;
        }
        if(delay<8000){
            assert(!obs.cancels && !obs.ends && obs.starts==1);
            assert(active ? engine.state==State::Stopping && obs.stops==1 :
                            engine.state==State::Starting && !obs.stops);
            continue;
        }
        assert(!engine.busy() && !engine.waiting && !engine.recordingMs(delay));
        assert(obs.recording==active && obs.cancels==1 && !obs.ends && !obs.stops);
        assert(engine.note.find("Check OBS")!=string::npos);
        obs.recording=true; // Even a file first seen on the next poll is off limits.
        pulse(delay+125);
        engine.event(second,delay+250,first.stamp+delay+250);
        engine.disarm(delay+250);pulse(delay+250);
        assert(obs.recording && obs.starts==1 && !obs.stops && !engine.busy());
        obs.recording=false;engine.notifyStopped();pulse(delay+500);
        assert(!obs.ends && obs.cancels==1);
        engine.rules.enabled=true;
        second.stamp=first.stamp+delay+1000;
        engine.event(second,delay+1000,second.stamp);
        obs.recording=true;pulse(delay+1100);
        assert(obs.starts==2 && engine.state==State::Live);
        engine.disarm(delay+1200);pulse(delay+1200);pulse(delay+1700);
        assert(obs.stops==1 && obs.ends==1 && obs.saved.stamp==second.stamp);
    }
    // Setup precedes the request. A blocking start can consume its
    // whole budget even though the dock is still on the same pulse.
    static i64 clockMs;
    for(int blocked:{7999,8000}){
        Delayed obs;
        Engine engine{obs,[]{return clockMs;}};engine.rules={true,false,true,15,20,0};
        auto first=*parse(date+raid);
        clockMs=12000;
        engine.event(first,100,first.stamp);
        clockMs+=blocked;obs.recording=true;
        engine.tick(100,first.stamp,100);
        assert(blocked<8000 ? engine.state==State::Live && engine.confirmed==clockMs :
                              !engine.busy() && obs.cancels==1);
        assert(obs.recording && !obs.stops && !obs.ends);
    }
    puts("PASS: OBS start deadline, queued pulls, late output and recovery.");
}
void specs(){
    startTimeout();
    stopNotifications();
    recordingOwnership();
    delayedRaidEnd();
    raidHandoff();
    delayedSuccess();
    keyRestarts();
    repeatedStarts();
    weakEnds();
    {Rig r;r.engine.rules.keys=true;
     r.line("CHALLENGE_MODE_START,\"The Blinding Vale\",2859,584,20,[10,9,147]");
     r.line("ZONE_CHANGE,2859,\"The Blinding Vale\",23");assert(r.obs.recording);
     r.line("ZONE_CHANGE,2694,\"Harandar\",0",295000);
     assert(!r.obs.recording && r.engine.current.endTime==r.now && r.engine.current.result==0 && r.engine.current.exitedKey);}
    {Rig r;r.engine.rules.keys=true;r.line(key);
     r.line("CHALLENGE_MODE_END,2813,1,20,12000,0");auto t=r.now;
     r.line("ZONE_CHANGE,2694,\"Harandar\",0");
     assert(r.engine.current.endTime==t&&r.engine.current.result==1&&!r.engine.current.exitedKey);}
    {Rig r;r.engine.rules.keys=true;r.line(key);r.line("COMBAT_LOG_VERSION,22");
     assert(!r.engine.current.endTime&&!r.engine.current.exitedKey);}
    {Rig r;r.line(raid);r.line("ZONE_CHANGE,2694,\"Harandar\",0");
     assert(!r.engine.current.endTime&&!r.engine.current.exitedKey);}
    assert(timestamp(date)%1000==486);
    for(int mask=0;mask<16;mask++){
        Rig r;r.engine.rules.mask=mask;
        for(int i=0;i<4;i++)assert(r.engine.rules.raid(difficulties[i])==bool(mask&(1<<i)));
        assert(!r.engine.rules.raid(8)&&!r.engine.rules.raid(23));
    }
    for(int d:{17,14,15,16}){
        Rig r;r.engine.rules.mask=15;
        r.line("ENCOUNTER_START,3492,\"Boss, A\","+std::to_string(d)+",20,3004");
        assert(r.obs.recording);
        r.line("ENCOUNTER_END,3492,\"Boss\","+std::to_string(d)+",20,1,3004",3004);
        r.tick(4999);assert(r.obs.recording);r.tick(1);
        assert(!r.obs.recording && r.obs.starts==1 && r.obs.stops==1);
    }
    {Rig r;r.line("ENCOUNTER_START,3492,\"Boss\",15,20,3004");r.line(key);assert(!r.obs.starts);
     r.line(raid,1000,31000);assert(!r.obs.starts);r.line(raid);
     r.line(raid,0);r.line("ENCOUNTER_END,3493,\"Boss\",16,20,0");
     r.line("ENCOUNTER_END,3492,\"Boss\",15,20,0");r.tick(6000);
     assert(r.obs.starts==1&&r.obs.stops==0);
     r.line(endRaid);r.line(endRaid);r.tick(4000);assert(r.obs.stops==1);}
    for(int n:{2,19,20,21,22,23,30}){
        Rig r;auto& rule=r.engine.rules;rule.keys=true;
        assert(rule.key(n)==(n>=20));
        r.line("CHALLENGE_MODE_START,\"Murder Row\",2813,587,"+std::to_string(n)+",[10,9]");
        assert(r.obs.recording==(n>=20));
        r.line("ZONE_CHANGE,2813,\"Murder Row\",8");
        r.line("ENCOUNTER_START,1,\"Boss\",8,5,2813");r.line("ENCOUNTER_END,1,\"Boss\",8,5,0");
        r.line("ENCOUNTER_START,1,\"Boss\",8,5,2813");r.line("ENCOUNTER_END,1,\"Boss\",8,5,1");
        r.line("CHALLENGE_MODE_END,987,1,0");r.tick(6000);assert(!r.obs.stops);
        r.line(endKey);r.tick(5000);assert(!r.obs.recording && r.obs.stops==r.obs.starts);
    }
    {Rig r;r.engine.rules.keys=true;r.line(key);r.line("ZONE_CHANGE,0,\"Outside\",0");
     r.line(endKey);assert(r.obs.stops==1);}
    {Rig r;r.obs.recording=true;r.line(raid);r.line(endRaid);r.tick(5000);
     assert(r.obs.recording && !r.obs.stops && !r.obs.starts);}
    {Rig r;r.obs.locked=true;r.line(raid);assert(!r.obs.starts);
     r.engine.rules.preview=true;r.line(raid);assert(r.engine.state==State::Preview);
     r.line(endRaid);r.tick(5000);assert(!r.engine.busy()&&!r.obs.starts&&!r.obs.stops);}
    {Rig r;r.line(raid);r.obs.recording=false;r.engine.stopped();r.obs.recording=true;
     r.line(endRaid);r.tick(5000);assert(r.obs.recording && !r.obs.stops);}
    {Rig r;r.line(raid);r.line(endRaid);r.line(raid);
     assert(r.obs.stops==1 && r.engine.waiting);r.engine.stopped();r.tick(125);
     assert(r.obs.recording && r.obs.starts==2);r.line(endRaid);r.tick(5000);assert(r.obs.stops==2);}
    {Rig r;r.line(raid);r.tick(420001);assert(r.obs.stops==1);}
    {Rig r;r.line(raid);r.line("COMBAT_LOG_VERSION,22,ADVANCED_LOG_ENABLED,1");assert(r.obs.stops==1);}
    {Rig r;r.line(raid);r.engine.disarm(r.now);r.tick();r.line(raid);assert(r.obs.stops==1 && r.obs.starts==1);}
    {Rig r;r.obs.fail=true;r.line(raid);r.tick(8000);assert(!r.engine.busy()&&!r.obs.stops);}
    {Rig r;r.obs.hang=true;r.line(raid);r.line(endRaid);r.tick(5000);
     for(int i=0;i<5;i++)r.tick(6000);
     assert(r.obs.stops==3 && r.engine.state==State::Stopping);}
    {Rig r;r.engine.rules.enabled=false;r.line(raid);assert(!r.obs.starts);}
    {Rules r;r.minimum=101;r.grace=30;r.normalize();
     assert(r.minimum==99&&r.grace==15);}
    {Decoder d;std::vector<Event> out;
     auto s="\xEF\xBB\xBF"+date+"ENCOUNTER_START,7,\"Boss, \"\"One\"\"\",14,20,10\r\n"+
         string(6000,'x')+"\n"+date+key+"\r\n"+date+endKey+"\n";
     for(char c:s)d.feed(string_view(&c,1),[&](const Event &e){out.push_back(e);});
     assert(out.size()==3&&out[0].name=="Boss, \"One\""&&out[1].level==20&&out[2].map==2813);}
    assert(!parse(date+"ENCOUNTER_START,x,\"Bad\",16,20"));
    assert(!parse(date+"CHALLENGE_MODE_START,\"Short\",123"));
    puts("PASS: difficulty masks, key bounds, parser, timing, repulls, preview, ownership, blocked helper, failures and stop guards.");
}
void replay(const wchar_t *file,int minimum){
    std::ifstream stream(std::filesystem::path(file),std::ios::binary);assert(stream);
    Decoder d;std::vector<char> block(256*1024);
    Rig r;r.engine.rules={true,false,true,15,minimum,5};
    int raidStarts=0,ends=0,keys=0,keyEnds=0,leaves=0,resets=0,counts[4]={};
    int matchedEnds=0;
    i64 last=0;
    auto push=[&](const Event &e){
        i64 now=std::max(last,e.stamp);last=now;
        auto update=[&](i64 t){r.engine.tick(t,t,t);if(r.engine.state==State::Stopping && !r.obs.recording)r.engine.stopped();};
        update(now);
        if(e.kind==Kind::Raid && r.engine.rules.raid(e.difficulty)){
            ++raidStarts;for(int i=0;i<4;i++)if(e.difficulty==difficulties[i])++counts[i];
        }
        if(e.kind==Kind::RaidEnd && r.engine.rules.raid(e.difficulty))++ends;
        if(e.key()){++keys;printf("  key +%d\n",e.level);}
        if(e.kind==Kind::KeyEnd)++keyEnds;
        int before=r.obs.stops;
        const bool wasFinishing=r.engine.due!=0;
        if(r.filter.allow(e,now))r.engine.event(e,now,now);
        if(!wasFinishing && r.engine.due && (e.kind==Kind::KeyEnd || e.kind==Kind::RaidEnd))++matchedEnds;
        update(now);update(now);
        if(r.obs.stops>before && e.kind==Kind::Zone)++leaves;
        if(r.obs.stops>before && e.kind==Kind::Reset)++resets;
    };
    while(stream){stream.read(block.data(),block.size());d.feed(string_view(block.data(),stream.gcount()),push);}
    assert(stream.eof());
    r.engine.tick(last+6000,last+6000,last);
    bool incomplete=r.obs.recording;
    if(incomplete){
        // Simulate a log that stops growing without an end event.
        r.engine.tick(last+420001,last+420001,last);
    }
    assert(!r.obs.recording && r.obs.starts==r.obs.stops);
    printf("  raid starts %d [LFR %d, N %d, H %d, M %d] ends %d, key starts %d ends %d, simulated starts %d stops %d (matched %d, exit %d, reset %d, silence %d), open %d\n",
        raidStarts,counts[0],counts[1],counts[2],counts[3],ends,keys,keyEnds,r.obs.starts,r.obs.stops,matchedEnds,leaves,resets,int(incomplete),int(r.obs.recording));
}
int wmain(int argc,wchar_t **argv){
    specs();
    int minimum=20;
    for(int i=1;i<argc;i++){
        if(std::wstring_view(argv[i]).starts_with(L"--min=")){
            minimum=int(std::wcstol(argv[i]+6,nullptr,10));
            if(minimum<2||minimum>99)return 2;
            continue;
        }
        printf("Replay %d (minimum +%d)\n",i,minimum);replay(argv[i],minimum);
    }
    return 0;
}
