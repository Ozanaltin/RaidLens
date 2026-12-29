// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the three consumers in dock order with an asynchronous fake recorder.
#include "../src/frontend.hpp"
#include <cassert>
using namespace rl;

struct TestHost : Frontend {
    using Frontend::Frontend;
    int starts=0,stops=0;
    bool recording=false;
    Event finalized{};
    bool active()override{return recording;}
    bool blocked()override{return false;}
    string prepare()override{return {};}
    void onBegin(const Event&)override{}
    void start()override{++starts;recording=true;}
    void stop()override{++stops;}
    void onEnd(const Event& run)override{
        finalized=run;
        Frontend::onEnd(run); // no owned file, no calls into OBS
    }
};
struct Scenario {
    Settings settings;
    Exporter exporter;
    wstring status;
    TestHost host{settings,exporter,status};
    Engine engine{host};
    LiveEventFilter filter;
    History& db=host.history;
    Encounter& timer=host.tracker.live;
    const i64 start=timestamp("12/15/2026 00:18:37.3773");
    const i64 exitMs=296443;
    const string key="CHALLENGE_MODE_START,\"The Blinding Vale\",2859,584,20,[10,9,147]";
    const string success="CHALLENGE_MODE_END,2859,1,20,288450,0,0";
    void send(const string& line,i64 ms,i64 delay=0){
        auto event=parse("12/15/2026 00:18:37.3773  "+line);assert(event);
        event->stamp=start+ms;
        auto now=ms+delay+1,wall=event->stamp+delay;
        if(!filter.allow(*event,wall))return;
        db.track(*event,wall);
        host.tracker.event(*event,now,wall);
        engine.event(*event,now,wall);
    }
    void tick(i64 ms){engine.tick(ms+1,start+ms,ms+1);}
    void leave(){
        send("ZONE_CHANGE,2859,\"The Blinding Vale\",23",2000);
        assert(timer.active()&&db.active==start);
        send("ZONE_CHANGE,2694,\"Harandar\",0",exitMs);
        assert(db.active==0 && timer.result=="Left instance");
    }
    void finalize(){
        host.recording=false;engine.stopped();
        assert(host.starts==1 && host.stops==1 && !engine.busy());
    }
    void checkExit(){
        auto a=db.lookup(start,-20,8);assert(a && !a->result && a->end==start+exitMs);
        assert(engine.current.exitedKey && !engine.current.result && engine.current.endTime==a->end);
    }
    explicit Scenario(bool enabled=true){
        engine.rules={enabled,false,true,15,20,5};
        send(key,0);tick(0);
        assert(host.starts==int(enabled));
    }
};
int wmain(){
    {
        Scenario s;s.leave();s.tick(s.exitMs);s.finalize();
        auto restart=s.exitMs+500;
        s.send(s.key,restart);s.tick(restart);
        s.send("CHALLENGE_MODE_END,2859,0,0,0",restart+100);
        s.send("CHALLENGE_MODE_END,584,0,0,0",restart+200);
        s.tick(restart+6000);
        auto a=s.db.lookup(s.start+restart,-20,8);
        assert(a && a->result==-1 && !a->end && s.db.active==a->start);
        assert(s.host.stops==1 && s.timer.active() && !s.engine.due);
        s.send(s.success,restart+296450);
        a=s.db.lookup(s.start+restart,-20,8);
        assert(a && a->result==1 && a->end==s.start+restart+296450);
        assert(s.db.rows.size()==2 && s.db.rows.front().result==0);
        assert(s.timer.official && s.engine.current.result==1);
    }
    for(bool stopping:{false,true}){
        Scenario s;s.leave();s.checkExit();
        if(stopping)s.tick(s.exitMs);
        auto deadline=s.engine.due;
        s.send(stopping?"CHALLENGE_MODE_END,584,1,20,288450":s.success,s.exitMs+10);
        assert(s.db.rows.size()==1 && s.db.rows[0].result==1);
        assert(s.timer.official && s.timer.result=="In time" && s.timer.frozenMs==288450);
        assert(s.engine.due==deadline);
        s.send(s.success,s.exitMs+80); // duplicate cannot move the recorded boundary
        s.tick(s.exitMs+100);s.finalize();
        assert(s.host.finalized.result==1 && !s.host.finalized.exitedKey);
        assert(s.host.finalized.endTime==s.start+s.exitMs+10 && s.db.rows[0].end==s.host.finalized.endTime);
        auto file=fs::absolute(fs::path("build")/(uuid()+".txt"));
        assert(s.db.write(file));Ledger restored;restored.read(file);
        assert(restored.rows.size()==1 && restored.rows[0].end==s.host.finalized.endTime && restored.rows[0].result==1);
        fs::remove(file);
    }
    for(auto wrong:{"CHALLENGE_MODE_END,2859,0,0,0","CHALLENGE_MODE_END,2859,1,19,1000",
                    "CHALLENGE_MODE_END,2813,1,20,1000","CHALLENGE_MODE_END,0,1,20,1000",
                    "CHALLENGE_MODE_END,2859,1,0,1000"}){
        Scenario s;s.leave();s.send(wrong,s.exitMs+50);s.checkExit();
        assert(s.timer.result=="Left instance");
    }
    for(auto boundary:{"COMBAT_LOG_VERSION,22","ZONE_CHANGE,2859,\"The Blinding Vale\",23"}){
        Scenario s;s.leave();s.send(boundary,s.exitMs+100);
        s.send(s.success,s.exitMs+200);s.checkExit();assert(!s.timer.official);
    }
    {
        Scenario s;s.leave();s.tick(s.exitMs);s.finalize();
        s.send(s.success,s.exitMs+10);s.checkExit();
        assert(s.host.finalized.exitedKey && s.timer.result=="Left instance");
    }
    {
        Scenario s;s.leave();s.send(s.key,s.exitMs+500);
        s.send(s.success,s.exitMs+600);s.checkExit();
        assert(s.db.rows.size()==2 && s.db.rows[1].result==-1 && !s.db.rows[1].end);
        assert(s.timer.active() && s.engine.waiting);
        s.tick(s.exitMs+600);s.finalize();s.tick(s.exitMs+700);
        assert(s.host.starts==2 && s.host.recording && !s.engine.due);
        s.send(s.success,s.exitMs+500+296450);
        assert(s.db.rows[1].result==1 && s.timer.official && s.engine.current.result==1);
    }
    {
        Scenario s;s.leave();s.send(s.success,s.exitMs+1,KeyExit::window);
        s.checkExit();assert(!s.timer.official);
    }
    {
        Scenario s(false);s.leave();s.send("CHALLENGE_MODE_END,2859,1,20,1800100",s.exitMs+5);
        assert(s.timer.official && s.timer.result=="Overtime" && s.db.rows[0].result==1);
        assert(!s.host.starts && !s.host.stops);
    }
    {
        Scenario s;s.send("CHALLENGE_MODE_END,2859,1,20,0",s.exitMs);
        assert(s.timer.result=="Complete" && !s.timer.official);
    }
    puts("PASS: key exit, confirmed completion, timing, reload, disambiguation, re-entry, reset and stop boundaries.");
    return 0;
}
