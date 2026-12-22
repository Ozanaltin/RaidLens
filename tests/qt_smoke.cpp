// SPDX-License-Identifier: GPL-2.0-or-later
// Optional isolated embedding check for the x64 Qt shipped in OBS 33.
// The test has its own QApplication. No OBS frontend API calls are made.
#include "../src/dock.hpp"
#include <cassert>
using namespace rl;
int wmain(int argc,wchar_t** args){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    if(argc!=2)return 2;
    wstring dir=args[1];
    SetDllDirectoryW(dir.c_str());
    SetEnvironmentVariableW(L"QT_QPA_PLATFORM_PLUGIN_PATH",join(dir,L"platforms").c_str());
    SetEnvironmentVariableW(L"QT_QPA_PLATFORM",L"windows");
    auto widgets=LoadLibraryW(join(dir,L"Qt6Widgets.dll").c_str());
    auto core=GetModuleHandleW(L"Qt6Core.dll");
    assert(widgets && core);
    assert(LoadLibraryW(join(dir,L"obs-frontend-api.dll").c_str()));
    assert(api.resolve());
    api.active=api.streaming=[](){return false;};
    api.log=nullptr;
    void (*ctor)(void*,int&,char**,int),(*dtor)(void*);
    void (*attribute)(void*,int,bool),(*show)(void*),(*send)(void*,int),(*process)(int);
    const char* (*version)();
    assert(symbol(version,core,"qVersion"));
    printf("Qt %s\n",version());
    assert(symbol(ctor,widgets,"??0QApplication@@QEAA@AEAHPEAPEADH@Z"));
    assert(symbol(dtor,widgets,"??1QApplication@@UEAA@XZ"));
    assert(symbol(attribute,widgets,"?setAttribute@QWidget@@QEAAXW4WidgetAttribute@Qt@@_N@Z"));
    assert(symbol(show,widgets,"?show@QWidget@@QEAAXXZ"));
    assert(symbol(send,core,"?sendPostedEvents@QCoreApplication@@SAXPEAVQObject@@H@Z"));
    assert(symbol(process,core,"?processEvents@QCoreApplication@@SAXV?$QFlags@W4ProcessEventsFlag@QEventLoop@@@@@Z"));
    void (*newDock)(void*,void*,int),(*dropDock)(void*),(*setWidget)(void*,void*),(*hide)(void*);
    uintptr_t (*internal)(void*);
    assert(symbol(newDock,widgets,"??0QDockWidget@@QEAA@PEAVQWidget@@V?$QFlags@W4WindowType@Qt@@@@@Z"));
    assert(symbol(dropDock,widgets,"??1QDockWidget@@UEAA@XZ"));
    assert(symbol(setWidget,widgets,"?setWidget@QDockWidget@@QEAAXPEAVQWidget@@@Z"));
    assert(symbol(hide,widgets,"?hide@QWidget@@QEAAXXZ"));
    assert(symbol(internal,widgets,"?internalWinId@QWidget@@QEBA_KXZ"));
    // Storage reserved only in this throwaway process for the external Qt object.
    alignas(64) unsigned char app[4096]{};
    int n=1;char name[]="RaidLensQtTest";char *argv[]={name,nullptr};
    ctor(app,n,argv,0x060b01);
    GdiplusStartupInput in;
    ULONG_PTR token=0;assert(GdiplusStartup(&token,&in,nullptr)==Ok);
    auto inst=GetModuleHandleW(nullptr);
    Dock d;
    d.settings.file.clear();d.settings.liveTimer=false;
    assert(d.create(inst));
    auto widget=api.createWidget(d.hwnd,height);
    assert(widget);
    alignas(64) unsigned char host[4096]{};
    newDock(host,nullptr,0);
    attribute(host,103,true);
    setWidget(host,widget);
    api.resize(host,340,395);
    auto report=[&](const char* where){
        process(0);send(nullptr,0);process(0);
        auto parent=(HWND)internal(widget);
        RECT rect{};GetWindowRect(d.hwnd,&rect);
        if(parent)MapWindowPoints(nullptr,parent,(POINT*)&rect,2);
        // Inspect only. Calling winId() here used to create a native surface
        // in the test itself, which masked the release build's restore issue.
        assert(IsWindow(d.hwnd) && parent && IsWindow(parent));
        if(std::string_view(where)!="registered"){
            assert(IsChild(parent,d.hwnd));
            const bool shown=!std::string_view(where).starts_with("hide");
            assert(!!(GetWindowLongPtrW(d.hwnd,GWL_STYLE)&WS_VISIBLE)==shown);
            if(shown){
                RECT area{};GetClientRect(parent,&area);
                assert(rect.left==0 && rect.top==0 && rect.right==area.right && rect.bottom==area.bottom);
                assert(d.width()>200 && d.visible()>100);
                assert(!GetWindow(d.hwnd,GW_CHILD) && !(GetWindowLongPtrW(d.hwnd,GWL_STYLE)&WS_VSCROLL));
                for(int id=0;id<Count;id++){
                    auto b=d.btn[id];
                    assert(b.left>=0 && b.right<=d.width() && b.right>b.left && b.bottom>b.top);
                    int x=(b.left+b.right)/2,y=(b.top+b.bottom)/2;
                    if(y>=0 && y<d.visible())assert(d.hit({x,y})==id);
                }
            }
        }
        printf("%s exists %d parent %d child %d own-visible %d pos %ld %ld size %d %d, controls %d\n",where,IsWindow(d.hwnd),!!parent,!!parent&&IsChild(parent,d.hwnd),!!(GetWindowLongPtrW(d.hwnd,GWL_STYLE)&WS_VISIBLE),rect.left,rect.top,d.width(),d.visible(),int(Count));
        fflush(stdout);
    };
    report("registered");
    show(host);report("show");
    hide(host);report("hide");
    show(host);report("reopen");
    api.resize(host,430,720);report("resize");
    api.resize(host,315,240);report("small");
    hide(host);report("hide again");
    show(host);report("open again");
    d.moveScroll(d.u(height));assert(d.scroll>0);
    api.resize(host,500,920);report("large");assert(!d.scroll);
    // Match reported sizes, including short and wide OBS layouts.
    const int sizes[][2]={{306,175},{744,279},{752,279},{748,279},{1071,280},{1067,280},
        {811,280},{807,280},{815,306},{360,820},{744,279}};
    d.demo.toggle(true,mono());
    auto inspect=[&]{
        int w=d.width(),h=d.visible();
        assert(w>=d.u(260) && h>0 && d.scroll<=d.maxScroll());
        auto screen=GetDC(d.hwnd);auto dc=CreateCompatibleDC(screen);
        auto bitmap=CreateCompatibleBitmap(screen,w,h);auto old=SelectObject(dc,bitmap);
        RECT r{0,0,w,h};FillRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
        SendMessageW(d.hwnd,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
        assert(GetPixel(dc,3,3)==ink(bg) && GetPixel(dc,w-2,h-2)==ink(bg));
        if(d.showing){
            auto card=d.orbitRect();
            assert(card.left>=0 && card.top>=0 && card.right<=w && card.bottom<=h);
            assert(!d.scroll&&!d.maxScroll()&&d.hit({d.u(38),d.u(25)})<0);
            assert(GetPixel(dc,(card.left+card.right)/2,(card.top+card.bottom)/2)!=ink(bg));
        }else if(!d.scroll){
            assert(GetPixel(dc,d.u(23),d.u(26))!=ink(bg));
            assert(GetPixel(dc,d.u(23),d.u(100))==ink(0x11222e));
        }
        if(d.maxScroll()){
            auto b=d.thumb();
            assert(GetPixel(dc,(b.left+b.right)/2,(b.top+b.bottom)/2)==ink(0x545a6b));
        }
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(d.hwnd,screen);
    };
    inspect();
    auto gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(int round=0;round<6;round++){
        d.syncView();
        if(d.showing!=(round<3))d.inspect();
        assert(d.showing==(round<3));
        for(auto& size:sizes){
            api.resize(host,size[0],size[1]);process(0);send(nullptr,0);process(0);
            auto parent=(HWND)internal(widget);RECT p{},r{};
            GetClientRect(parent,&p);GetWindowRect(d.hwnd,&r);MapWindowPoints(nullptr,parent,(POINT*)&r,2);
            assert(r.left==0 && r.top==0 && p.right==r.right && p.bottom==r.bottom);
            d.moveScroll(round%3==0?0:round%3==1?d.u(140):d.maxScroll());
            inspect();
        }
    }
    int delta=int(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS))-int(gdi);
    printf("66 dock layouts with actual snapshot and scroll checks. GDI delta %d.\n",delta);
    assert(delta<12 && d.demo.example.active() && !d.engine.busy() && !d.engine.rules.enabled);
    hide(host);
    alignas(64) unsigned char second[4096]{};
    newDock(second,nullptr,0);attribute(second,103,true);
    setWidget(host,nullptr);setWidget(second,widget);
    api.resize(second,360,460);show(second);show(widget);report("reparent");
    hide(second);dropDock(second);dropDock(host);send(nullptr,52);
    if(d.hwnd)DestroyWindow(d.hwnd);
    UnregisterClassW(L"RaidLensNativeDockV1",inst);GdiplusShutdown(token);
    dtor(app);
    puts("PASS: Qt host teardown.");
    return 0;
}
