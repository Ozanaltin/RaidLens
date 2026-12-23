// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated, hidden Win32 renderer. Uses the real dock class with a fake recorder.
#include "../src/dock.hpp"
#include <cassert>
#include <cstdio>
using namespace rl;
static int starts=0,stops=0;
static void render(Dock& d,const wchar_t *path){
    int w=d.width(),h=d.visible();
    auto screen=GetDC(d.hwnd), dc=CreateCompatibleDC(screen);
    HBITMAP image=CreateCompatibleBitmap(screen,w,h);
    auto old=SelectObject(dc,image);
    RECT r{0,0,w,h};
    FillRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
    SendMessageW(d.hwnd,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,3,3)==ink(bg) && GetPixel(dc,w-2,h-2)==ink(bg));
    SelectObject(dc,old);
    {
        Bitmap output(image,nullptr);
        CLSID png{};
        CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
        assert(output.Save(path,&png,nullptr)==Ok);
    }
    DeleteObject(image);DeleteDC(dc);ReleaseDC(d.hwnd,screen);
}
int wmain(){
    ULONG_PTR token=0;GdiplusStartupInput in;
    assert(GdiplusStartup(&token,&in,nullptr)==Ok);
    auto inst=GetModuleHandleW(nullptr);
    api.active=[](){return false;};api.start=[](){++starts;};api.stop=[](){++stops;};
    {
        Dock d;
        wchar_t cwd[1024]{};GetCurrentDirectoryW(1024,cwd);
        wstring base=join(cwd,L"build\\mock-"+std::to_wstring(GetCurrentProcessId()));
        assert(CreateDirectoryW(base.c_str(),nullptr));
        d.settings.file=join(base,L"settings.ini");
        d.settings.folder=base;
        assert(d.create(inst));
        SetWindowPos(d.hwnd,nullptr,0,0,d.u(360),d.u(height),SWP_NOZORDER|SWP_NOACTIVATE);
        assert(!d.engine.rules.enabled && d.engine.rules.preview);
        d.settings.folder=defaultLogs();
        render(d,L"build\\default.png");
        d.settings.folder=base;
        auto click=[&](int id){
            if(d.showing)SendMessageW(d.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            auto r=d.btn[id];int x=(r.right+r.left)/2,y=(r.bottom+r.top)/2;
            assert(d.hit({x,y})==id);
            SendMessageW(d.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            SendMessageW(d.hwnd,WM_LBUTTONUP,0,MAKELPARAM(x,y));
            SendMessageW(d.hwnd,WM_MOUSELEAVE,0,0);
        };
        assert(d.reading && !d.engine.rules.enabled);
        static int opened=0;
        d.openSupport=[](HWND,const wstring& url){
            assert(url==L"https://github.com/Ozanaltin/RaidLens/blob/main/SUPPORT.md");
            return ++opened==1;
        };
        assert(d.btn[Support].bottom<=d.visible() && d.btn[Support].top>d.btn[Browse].bottom);
        click(Support);
        assert(opened==1 && d.msg.empty());
        d.focusId=Browse; d.nextControl(false);
        assert(d.focusId==Support);
        SendMessageW(d.hwnd,WM_KEYDOWN,VK_RETURN,0);
        SendMessageW(d.hwnd,WM_KEYDOWN,VK_RETURN,1LL<<30);
        assert(opened==2 && !d.msg.empty() && !d.engine.rules.enabled && !starts && !stops);
        d.msg.clear(); d.tabFocus=false; d.focusId=-1;
        assert(d.btn[UpdateAction].bottom<=d.visible()&&d.btn[Daily].top>d.btn[Support].bottom);
        assert(d.settings.daily);
        click(Daily);
        Settings prefs;Rules rules;prefs.file=d.settings.file;prefs.load(rules);
        assert(!prefs.daily);
        api.streaming=[](){return true;};
        click(CheckUpdate);
        assert(!d.updater.busy()&&!d.msg.empty());
        click(Daily);
        d.updater.next=0;d.pulse();
        assert(d.updater.next>mono()&&!d.updater.busy());
        api.streaming=nullptr;
        d.msg.clear(); d.tabFocus=false; d.focusId=-1;
        auto& studio=d.front.studio;
        studio.info.id="raid";studio.info.scenes={{"raid",L"World of Warcraft"}};
        studio.info.audio={{"one",L"Wow"},{"two",L"Discord"},{"three",L"YouTube Music"},
            {"four",L"Followers",L"Alerts"},{"five",L"Mic/Aux",L"Global devices",L"Muted",true},
            {"six",L"Desktop Audio",L"Global devices",L"",true}};
        studio.prefs().custom=true;studio.prefs().selected="raid";studio.selected()={"one","two"};
        click(MixPanel);assert(d.page==1);
        render(d,L"build\\audio.png");d.changePage(0);
        studio.info={};studio.options.clear();
        auto& db=d.front.history;
        for(int i=0;i<8;++i){
            i64 start=1797193189635LL+i*420000;
            Attempt a{start,start+175000+i*12400,3492,15,0,"Ula'tek","Player-Realm"};
            if(i!=7){a.link={"abcdefghijklmnop",i+2};a.phase="Phase 2";a.pct=std::to_string(55-i*6)+".2%";}
            db.rows.push_back(a);
        }
        db.order();click(HistoryPanel);assert(d.page==2);
        render(d,L"build\\history.png");d.changePage(0);db.rows.clear();
        click(TryRaid);
        assert(d.demo.example.active()&&!d.demo.example.key());
        d.settings.folder=defaultLogs();
        assert(d.showing && d.readingAt(mono()).mode==L"DEMO");
        SetWindowPos(d.hwnd,nullptr,0,0,d.u(366),d.u(166),SWP_NOZORDER|SWP_NOACTIVATE);
        render(d,L"build\\raid.png");
        SetWindowPos(d.hwnd,nullptr,0,0,d.u(366),d.u(240),SWP_NOZORDER|SWP_NOACTIVATE);
        click(TryKey);assert(d.demo.example.key());
        SetWindowPos(d.hwnd,nullptr,0,0,d.u(366),d.u(166),SWP_NOZORDER|SWP_NOACTIVATE);
        render(d,L"build\\key.png");
        assert(!GetWindow(d.hwnd,GW_CHILD));
        auto resize=[&](int w,int h){
            SetWindowPos(d.hwnd,nullptr,0,0,d.u(w),d.u(h),SWP_NOZORDER|SWP_NOACTIVATE);
        };
        resize(306,175);
        assert(d.showing && d.maxScroll()==0);
        render(d,L"build\\compact.png");
        SendMessageW(d.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(100,80));
        SendMessageW(d.hwnd,WM_LBUTTONUP,0,MAKELPARAM(100,80));
        assert(d.maxScroll()>0 && !d.showing && !d.engine.rules.enabled);
        SendMessageW(d.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,-120),0);
        assert(d.scroll==d.u(38));
        auto thumb=d.thumb();
        SendMessageW(d.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(thumb.left,thumb.top+1));
        assert(d.dragOffset==1);
        SendMessageW(d.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(thumb.left,d.visible()-1));
        SendMessageW(d.hwnd,WM_LBUTTONUP,0,MAKELPARAM(thumb.left,d.visible()-1));
        assert(d.scroll==d.maxScroll());
        SendMessageW(d.hwnd,WM_KEYDOWN,VK_HOME,0);assert(!d.scroll);
        SetWindowPos(d.hwnd,nullptr,0,0,245,199,SWP_NOZORDER|SWP_NOACTIVATE);
        assert(d.btn[LiveTimer].right<=d.btn[TryRaid].left);
        assert(d.btn[TryKey].right<d.width());
        SetWindowPos(d.hwnd,nullptr,0,0,744,279,SWP_NOZORDER|SWP_NOACTIVATE);
        d.inspect();assert(d.showing && !d.scroll);
        render(d,L"build\\resize.png");
        d.inspect();assert(!d.showing);
        RECT a=d.btn[Arm];
        SendMessageW(d.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(a.left+5,a.top+5));
        assert(d.pressed==Arm);
        resize(1071,280);resize(744,279);
        SendMessageW(d.hwnd,WM_LBUTTONUP,0,MAKELPARAM(a.left+5,a.top+5));
        assert(!d.engine.rules.enabled && d.demo.example.key());
        resize(360,height);assert(!d.scroll);
        d.demo.tick(d.demo.began+5000);assert(d.demo.example.deaths==1);
        click(TryKey);assert(!d.demo.example.present);
        assert(!starts && !stops && d.engine.state==State::Idle);
        d.settings.folder=base;
        click(LiveTimer);assert(!d.reading);
        click(LiveTimer);assert(d.reading);
        click(Keys); click(Heroic);click(RaiseMin);click(LowerMin);
        d.settings.automatic=false;d.settings.archonDir=L"D:\\WowRecordings\\warcraft-live";click(Archon);
        assert(d.settings.archon);click(Custom);assert(!d.settings.archon);click(Archon);
        assert(d.engine.rules.mask==12 && d.engine.rules.keys && d.engine.rules.minimum==20 && d.engine.rules.key(30));
        click(Arm);
        assert(d.engine.rules.enabled);
        click(TryKey);assert(!d.demo.example.present);
        d.engine.note="Waiting for the next pull";
        for(int i=0;i<40&&d.watcher.status!=FileState::Waiting;i++)Sleep(50);
        assert(d.watcher.status==FileState::Waiting);
        wstring file=join(base,L"WoWCombatLog-test.txt");
        SYSTEMTIME st;GetLocalTime(&st);
        char text[256];snprintf(text,sizeof(text),"%d/%d/%d %02d:%02d:%02d.%03d0  CHALLENGE_MODE_START,\"Murder Row\",2813,587,20,[1,2]\r\n",
             st.wMonth,st.wDay,st.wYear,st.wHour,st.wMinute,st.wSecond,st.wMilliseconds);
        auto h=CreateFileW(file.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,0,nullptr);
        assert(h!=INVALID_HANDLE_VALUE);
        DWORD n;
        WriteFile(h,text,27,&n,nullptr);FlushFileBuffers(h);
        Sleep(1150);d.pulse();
        assert(d.engine.state==State::Idle);
        WriteFile(h,text+27,DWORD(strlen(text)-27),&n,nullptr);CloseHandle(h);
        for(int j=0;j<35&&!d.engine.busy();j++){Sleep(100);d.pulse();}
        assert(d.engine.state==State::Preview && d.tracker.live.key() && d.tracker.live.pull.level==20);
        d.tracker.live.startTick=mono()-792000;
        d.tracker.live.deaths=2;d.tracker.live.penalty=30;
        d.settings.folder=defaultLogs();
        assert(d.showing&&d.readingAt(mono()).mode==L"PREVIEW");
        render(d,L"build\\preview.png");
        d.settings.folder=base;
        click(Arm);d.pulse();
        assert(!d.engine.busy() && !d.engine.rules.enabled && starts==0 && stops==0);
        assert(d.tracker.live.active() && d.reading);
        auto append=[&](const char *event){
            SYSTEMTIME stamp;GetLocalTime(&stamp);
            char record[512];snprintf(record,sizeof(record),"%d/%d/%d %02d:%02d:%02d.%03d0  %s\r\n",
                stamp.wMonth,stamp.wDay,stamp.wYear,stamp.wHour,stamp.wMinute,stamp.wSecond,stamp.wMilliseconds,event);
            HANDLE out=CreateFileW(file.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
            assert(out!=INVALID_HANDLE_VALUE);
            WriteFile(out,record,DWORD(strlen(record)),&n,nullptr);CloseHandle(out);
        };
        append("CHALLENGE_MODE_END,2813,1,20,815110,0,0");
        for(int i=0;i<25&&!d.tracker.live.finished;i++){Sleep(70);d.pulse();}
        assert(d.tracker.live.frozenMs==815110);
        append("ENCOUNTER_START,3492,\"Ula'tek\",16,20,3004");
        for(int i=0;i<25&&!d.tracker.live.active();i++){Sleep(70);d.pulse();}
        assert(d.tracker.live.active() && d.tracker.live.raid=="The Venomous Abyss");
        assert(!d.engine.busy() && !d.engine.rules.enabled && !starts && !stops);
        click(TryKey);assert(!d.demo.example.present);
        append("ENCOUNTER_END,3492,\"Ula'tek\",16,20,0,2000");
        for(int i=0;i<25&&d.tracker.live.active();i++){Sleep(70);d.pulse();}
        assert(d.tracker.live.finished);
        click(Keys);click(Arm);
        append("CHALLENGE_MODE_START,\"Murder Row\",2813,587,18,[10,9,147]");
        for(int i=0;i<25&&!d.tracker.live.active();i++){Sleep(70);d.pulse();}
        assert(d.tracker.live.active() && d.tracker.live.pull.level==18 && !d.engine.busy());
        assert(starts==0 && stops==0);
        click(Arm);click(Keys);
        Settings check;check.file=d.settings.file;Rules read;check.load(read);
        assert(check.liveTimer && read.keys && read.mask==12 && check.archon && !check.automatic && check.archonDir==d.settings.archonDir && check.folder==base);
        DestroyWindow(d.hwnd);
        DeleteFileW(file.c_str());DeleteFileW(check.file.c_str());RemoveDirectoryW(base.c_str());
    }
    UnregisterClassW(L"RaidLensNativeDockV1",inst);GdiplusShutdown(token);
    puts("PASS: timer demos, split starts, unarmed raids, filtered key, preview, disarm, persisted settings. Zero recording requests.");
}
