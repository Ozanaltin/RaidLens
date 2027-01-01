// SPDX-License-Identifier: GPL-2.0-or-later
// Simulated OBS confirmations, real clock, history and Windows renderer.
#include "../src/dock.hpp"
#include <cassert>
#include <cstdio>
using namespace rl;
static bool active=false,paused=false;
static void capture(Surface& sheet,const wchar_t* file){
    SelectObject(sheet.dc,sheet.prior);
    {Bitmap image(sheet.image,nullptr);CLSID png{};
    CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
    assert(image.Save(file,&png,nullptr)==Ok);}
    SelectObject(sheet.dc,sheet.image);
}
static void test(){
    api.active=[](){return active;};api.paused=[](){return paused;};
    api.start=[](){abort();};api.stop=[](){abort();};
    Dock d;
    d.hwnd=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,732,332,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(d.hwnd);
    const i64 now=mono(),t=1797199189635LL;
    Event raid{Kind::Raid,t,3492,15,0,3004,"Ula'tek"};
    Event key{Kind::Key,t+400000,587,0,20,2813,"Murder Row"};
    auto& h=d.front.history;auto& e=d.engine;
    for(int i=0;i<27;i++){
        i64 start=i<20?t-20000000+i*300000:t-(27-i)*300000;
        Attempt a{start,start+120000,3492,15,0,"Ula'tek","Example-Realm"};
        a.movie=L"previous-"+std::to_wstring(i)+L".mkv";h.rows.push_back(a);
    }
    for(int i=0;i<12;i++){
        i64 start=t-80000000+i*2000000;
        Attempt a{start,start+1000000,-(14+i),8,0,"Murder Row","Example-Realm"};
        a.movie=L"key-"+std::to_wstring(i)+L".mkv";h.rows.push_back(a);
    }
    Attempt excluded{t-87000000,t-86900000,3492,16,1,"Ula'tek","Example-Realm"};
    excluded.movie=L"other-difficulty.mkv";h.rows.push_back(excluded);
    excluded.start-=200000;excluded.diff=8;excluded.id=-20;excluded.name="Other instance";h.rows.push_back(excluded);
    h.track(raid,t);h.track(raid,t);
    assert(h.pullFor(raid)==8&&h.savedFor(raid)==27&&h.savedFor(key)==12);
    h.merge({t,0,3492,15,-1,"Ula'tek","Example-Realm"});h.touch();
    assert(h.pullFor(raid)==8);
    e.current=raid;e.began=now-1700;e.state=State::Starting;e.rules.enabled=true;
    d.refreshClock(now,true);
    assert(d.showing&&d.readingAt(now).mode==L"STARTING"&&d.readingAt(now).clock==L"--:--");
    active=true;e.tick(now,t,now);
    assert(d.readingAt(now).clock==L"00:00"&&d.readingAt(now).mode==L"REC");
    paused=true;e.tick(now+2000,t,now+2000);
    assert(d.readingAt(now+7000).clock==L"00:02"&&d.readingAt(now+7000).mode==L"PAUSED");
    paused=false;e.tick(now+7000,t,now+7000);
    auto sample=d.readingAt(now+282000);
    assert(sample.title==L"Ula'tek"&&sample.subtitle==L"Heroic   \u00b7   Pull #8");
    assert(sample.clock==L"04:37"&&sample.total==L"27 saved recordings");
    HDC screen=GetDC(d.hwnd);Surface sheet;
    assert(sheet.fit(screen,1536,380));ReleaseDC(d.hwnd,screen);
    rule(sheet.dc,0,0,1536,380,bg);
    auto draw=[&](int pos,i64 time){
        d.scale=2.0;
        int saved=SaveDC(sheet.dc);OffsetViewportOrgEx(sheet.dc,pos,24,nullptr);
        d.orbit(sheet.dc,time);RestoreDC(sheet.dc,saved);
    };
    draw(24,now+282000);
    e.state=State::Stopping;
    assert(d.readingAt(now+283000).clock==L"04:38");
    active=false;e.stopped();d.syncView();assert(!d.showing);
    auto dir=fs::path(L"build")/wide(uuid());
    assert(fs::create_directory(dir));
    auto mkv=fs::absolute(dir/L"original.mkv"),mp4=fs::absolute(dir/L"export.mp4");
    std::ofstream(mkv)<<"original";std::ofstream(mp4)<<"export";
    assert(h.onFile(raid,mkv.wstring()));assert(h.onFile(raid,mkv.wstring()));
    assert(h.savedFor(raid)==28);
    auto copy=*h.lookup(t);copy.movie=mp4.wstring();copy.original.clear();
    h.merge(copy);h.merge(copy);h.touch();assert(h.savedFor(raid)==28);
    assert(h.lookup(t)->playback()==mp4);
    assert(h.write(dir/L"history.txt"));
    assert(fs::remove(mkv));
    Ledger exported;exported.read(dir/L"history.txt");
    assert(exported.lookup(t)->playback()==mp4&&exported.savedFor(raid)==28);
    assert(fs::remove(mp4));
    Ledger missing;missing.read(dir/L"history.txt");
    assert(missing.lookup(t)->playback().empty()&&missing.savedFor(raid)==28);
    std::ofstream(mkv)<<"original";
    Ledger restored;restored.read(dir/L"history.txt");
    assert(restored.lookup(t)->playback()==mkv&&restored.savedFor(raid)==28);
    assert(restored.pullFor(raid)==8&&restored.savedFor(key)==12);
    std::ofstream(dir/L"legacy.txt")<<t<<" 0 3492 15 0 1 0 \"Ula'tek\" \"Sample\" \"abcdefghijklmnop\" 9 \"\" \"\" \"first.mkv\"\n";
    Ledger legacy;legacy.read(dir/L"legacy.txt");
    assert(legacy.savedFor(raid)==1&&legacy.lookup(t)->manual&&legacy.lookup(t)->link.fight==9);
    assert(fs::remove(mkv)&&fs::remove(dir/L"history.txt")&&fs::remove(dir/L"legacy.txt")&&fs::remove(dir));
    e.current=key;e.state=State::Starting;e.began=now;active=true;
    h.track(key,key.stamp);e.tick(now,key.stamp,now);d.syncView();
    d.tracker.live.start(key,now,key.stamp,"");
    d.tracker.live.penalty=60;d.tracker.live.deaths=4;
    Event boss{Kind::Raid,key.stamp+3000,3285,8,0,2813,"Dungeon boss"};
    e.event(boss,now+3000,boss.stamp);
    assert(!e.due&&e.state==State::Live);
    auto k=d.readingAt(now+814000);
    assert(k.clock==L"13:34"&&k.title==L"Murder Row"&&k.subtitle==L"Mythic +20"&&k.total==L"12 saved recordings");
    assert(d.readingAt(now+3601000).clock==L"60:01");
    draw(780,now+814000);capture(sheet,L"build\\Orbit-044.png");
    active=false;e.stopped();assert(d.readingAt(now).mode==L"OFF");
    e.state=State::Preview;assert(d.readingAt(now).mode==L"PREVIEW"&&d.readingAt(now).clock==L"--:--");
    e.state=State::Starting;e.began=now;e.tick(now+8100,key.stamp,now+8100);
    assert(!e.busy()&&d.readingAt(now+8100).mode==L"OFF"&&h.savedFor(key)==12);
    DestroyWindow(d.hwnd);d.hwnd=nullptr;
}
int wmain(){
    ULONG_PTR token=0;GdiplusStartupInput input;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return 1;
    test();GdiplusShutdown(token);
    puts("PASS: Orbit fields, confirmation, pauses, tail, failed starts, session numbering, cross-level totals, deduplication, migration and fallback.");
    return 0;
}
