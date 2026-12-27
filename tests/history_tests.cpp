#include "../src/history.hpp"
#include <cassert>
using namespace rl;
int wmain(int argc,wchar_t** args){
    if(argc<2)return 2;SetDllDirectoryW(args[1]);
    assert(LoadLibraryW(join(args[1],L"obs-frontend-api.dll").c_str()));
    assert(LoadLibraryW(join(args[1],L"Qt6Widgets.dll").c_str()));
    assert(api.resolve()&&ob.resolve());
    {History runs;
     auto key=*parse("12/15/2026 00:18:37.3773  CHALLENGE_MODE_START,\"The Blinding Vale\",2859,584,20,[10,9,147]");
     auto exit=*parse("12/15/2026 00:23:33.8203  ZONE_CHANGE,2694,\"Harandar\",0");
     runs.track(key,key.stamp);runs.track(exit,exit.stamp);
     assert(runs.active==0&&runs.rows.size()==1&&runs.rows.front().result==0&&runs.rows.front().end==exit.stamp);}
    History h;
    auto file=fs::absolute(fs::path("build")/(uuid()+".txt"));
    Event e{Kind::Raid,1797199189635LL,3492,15,0,3004,"Ula'tek"};
    h.track(e,e.stamp);h.track(e,e.stamp);
    assert(h.rows.size()==1&&h.rows[0].end==0);
    e.kind=Kind::RaidEnd;e.result=0;e.stamp+=26000;h.track(e,e.stamp);
    assert(h.rows[0].end==e.stamp&&h.rows[0].result==0);
    // A replay must not reopen a finished pull and overwrite its wipe.
    Event replay=e;replay.kind=Kind::Raid;replay.stamp-=26000;
    h.track(replay,e.stamp);assert(!h.active);
    Event stray=e;stray.result=1;stray.stamp+=1000;h.track(stray,stray.stamp);
    assert(h.rows.size()==1&&h.rows[0].end==e.stamp&&h.rows[0].result==0);
    auto a=h.rows.front();a.link={"abcdefghijklmnop",12};a.player="Test-Realm";h.merge(a);
    assert(h.rows.size()==1&&h.rows.front().link.fight==12);
    assert(h.report(e.stamp)==a.link&&h.report(e.stamp+91*60000).code.empty());
    auto testFolder=fs::absolute(fs::path("build")/uuid());fs::create_directories(testFolder);
    auto log=testFolder/L"archon-app-test.log";
    {std::ofstream f(log);f<<"[Uploader] Starting live log operation\nReport code: 1234567812345678\n";}
    h.currentReport=liveReport(testFolder.wstring());
    assert(h.report(e.stamp).code=="1234567812345678"&&!h.report(e.stamp).valid());
    {std::ofstream f(log,std::ios::app);f<<"[Uploader] Operation finished\n";}
    h.currentReport=liveReport(testFolder.wstring());
    assert(h.currentReport.code.empty());fs::remove(log);fs::remove(testFolder);
    a.link.fight=13;h.merge(a);assert(!h.rows[0].link.valid()&&h.rows[0].ambiguous);
    assert(!Link::parse("https://bad.site/reports/abcdefghijklmnop?fight=9").valid());
    assert(!Link::parse("https://warcraftlogs.com/reports/abcdefghijklmnop?fight=last").valid());
    assert(h.attach(h.rows[0],Link::parse("https://warcraftlogs.com/reports/abcdefghijklmnop#type=damage-done&fight=11"),true));
    h.merge(a);assert(h.rows[0].link.fight==11);
    assert(h.write(file)); Ledger copy;copy.read(file);assert(copy.rows[0].link.fight==11&&copy.rows[0].manual);
    fs::remove(file);
    if(argc>2){
        h.rows.clear();h.importFolder(args[2]);for(auto& a:h.pending)h.merge(a);
        h.order();printf("Imported %zu attempts. ",h.rows.size());fflush(stdout);
        if(argc>3){
            std::vector<Attempt> pulls;
            for(auto& a:h.rows)if(a.id==3492&&a.diff==16&&a.start>=1797189278864LL && a.start<=1797199189635LL)pulls.push_back(a);
            printf("Session: %zu pulls\n",pulls.size());fflush(stdout);
            assert(pulls.size()==27);std::set<string> urls;
            for(int i=0;i<27;i++){
                auto &a=pulls[i];assert(a.pull==i+1&&a.session==pulls[0].session&&playable(a.movie)&&a.link.valid());
                assert(a.player==pulls.front().player&&a.phase!=""&&!a.pct.empty());
                urls.insert(a.link.url());
            }
            assert(urls.size()==27&&pulls[8].link.fight==10&&pulls[13].link.fight==1&&pulls[25].link.fight==13);
            assert(pulls[12].link.code!=pulls[13].link.code);
            assert(h.write(file));Ledger restored;restored.read(file);assert(restored.rows.size()==h.rows.size());
            for(auto& a:pulls){auto r=restored.lookup(a.start);assert(r&&r->link==a.link&&r->pull==a.pull);}
            fs::remove(file);
        }
    }
    puts("PASS: pull history, pending, dedup, conflict, fixed links, persistence and manual fallback.");
}
