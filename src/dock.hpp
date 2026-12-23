// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "frontend.hpp"
#include "converter.hpp"
#include "updates.hpp"
#include "hotkey.hpp"
#include "cover.hpp"
#include "encounter.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <cmath>
namespace rl {
using namespace Gdiplus;
constexpr int bg=0x101219, panel=0x1b1e29, line=0x303442, txt=0xf5f6fc, muted=0xadb4c7,
    dim=0x929bad, violet=0x58e2d1, purple=0x219e94, green=0x59dcaf, amber=0xffc56d;
inline Color color(int v){return Color(0xff000000u|unsigned(v));}
inline COLORREF ink(int v){return RGB(v>>16,(v>>8)&255,v&255);}
inline void box(HDC dc,int x,int y,int w,int h,int r,int fill,int border=-1){
    if(w<=0||h<=0)return;
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    GraphicsPath p;
    int d=std::min({r*2,w-1,h-1});
    if(d>0){
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d-1,y,d,d,270,90);
        p.AddArc(x+w-d-1,y+h-d-1,d,d,0,90);p.AddArc(x,y+h-d-1,d,d,90,90);p.CloseFigure();
    }else p.AddRectangle(Rect(x,y,w,h));
    SolidBrush b(color(fill));g.FillPath(&b,&p);
    if(border>=0){Pen pen(color(border));g.DrawPath(&pen,&p);}
}
inline void stroke(HDC dc,int x,int y,int x2,int y2,int c,float thick=1.7f){
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen pen(color(c),thick);pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen,x,y,x2,y2);
}
inline void label(HDC dc,const wstring& s,int x,int y,int w,int h,int size,int col,int weight=400,UINT pos=DT_LEFT){
    HFONT f=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
              CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto old=SelectObject(dc,f);
    SetTextColor(dc,ink(col));SetBkMode(dc,TRANSPARENT);
    RECT r{x,y,x+w,y+h};
    DrawTextW(dc,s.c_str(),-1,&r,pos|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,old);DeleteObject(f);
}
#include "orbit_art.hpp"
enum Button { Arm, Preview, Finder, Normal, Heroic, Mythic, Keys, LowerMin, RaiseMin, LessTail, MoreTail, Browse, Custom, Archon, Output, Detect, LiveTimer, TryRaid, TryKey, MixPanel, HistoryPanel, ReportLink, LastLink, Support, Daily, CheckUpdate, UpdateAction, Count };
constexpr const wchar_t *names[]={L"Enable RaidLens",L"Preview only",L"LFR",L"Normal",L"Heroic",L"Mythic",
    L"Mythic+",L"Decrease minimum",L"Increase minimum",
    L"Decrease stop delay",L"Increase stop delay",L"Browse for combat logs",L"Custom folder",L"Use Archon",L"Select output folder",L"Find Archon folder",L"Live timer",L"Test raid",L"Test key",L"Audio & cover",L"Attempt history",L"Current report",L"Last pull",L"Support RaidLens  \u2197",L"Daily checks",L"Check updates",L"Update options"};
static_assert(std::size(names)==Count);
constexpr int timerSpace=228,height=724+timerSpace;
inline constexpr wchar_t supportUrl[]=L"https://github.com/Ozanaltin/RaidLens/blob/main/SUPPORT.md";
struct Dock {
    HWND hwnd=nullptr,hostWindow=nullptr;
    decltype(&launch) openSupport=&launch;
    bool panelVisible=false,paintLogged=false;
    // One raster surface. Controls are hit regions in the same coordinates as the paint.
    std::array<RECT,Count> btn{};
    int hover=-1,pressed=-1,focusId=-1,dragOffset=-1,wheelRemainder=0;
    bool tabFocus=false,tracking=false;
    i64 settleAt=0;
    Settings settings;
    updates::Updater updater;
    Exporter worker;
    wstring notice;
    Frontend front{settings,worker,notice};
    Engine engine{front};
    Encoding encoding=Encoding::Idle;
    i64 nextEncoder=0;
    bool finding=false;
    Watcher watcher;
    double scale=1;
    int scroll=0;
    bool conflict=false,choosing=false;
    std::atomic_bool closing{false};
    i64 check=0,flash=0;
    std::atomic_bool ended{false};
    string previous;
    State oldState=State::Idle;
    FileState oldFile=FileState::Off;
    int u(int v)const{return int(std::round(v*scale));}
    int width()const{RECT r{};GetClientRect(hwnd,&r);return r.right;}
    int visible()const{RECT r{};GetClientRect(hwnd,&r);return r.bottom;}
    void redraw(){
        if(hwnd)RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_NOCHILDREN);
    }
    Tracker& tracker=front.tracker;
    Demo demo;
    i64 armedAt=0,shownSec=-1;
    // Demo events are display-only. Real events always take priority.
    const Encounter& displayed()const{return demo.example.present?demo.example:tracker.live;}
#include "orbit.inc"
    void drawEncounter(HDC dc,i64){
        const int p=u(15),w=width()-p*2,x=p+u(14);
        box(dc,p,u(54),w,u(112),u(11),0x11222e,0x23404b);
        auto& c=tracker.live;
        auto info=readingAt(mono());
        bool show=c.present && c.finished;
        wstring lastTitle=show?wide(c.pull.name):settings.liveTimer?L"Waiting for a pull":L"Live timer off";
        wstring lastDetail=show?wide(c.result):L"Orbit opens automatically during a pull.";
        label(dc,inspecting?L"ORBIT    /    ESC TO RETURN":show?L"LAST ENCOUNTER":L"ORBIT",x,u(64),w-u(28),u(22),u(11),violet,700);
        label(dc,inspecting?info.title:lastTitle,x,u(86),w-u(28),u(35),u(20),txt,700);
        label(dc,inspecting?info.subtitle:lastDetail,x,u(123),w-u(28),u(26),u(13),muted,500);
    }
    void updateWatch(bool restart=false){
        if(engine.rules.enabled || settings.liveTimer){
            if(!reading || restart)watcher.start(settings.folder);
            reading=true;
        }else if(reading){watcher.stop();reading=false;}
    }
    bool reading=false;
    void refreshClock(i64 now,bool dirty){
        syncView();
        if(!showing)return;
        i64 secs=engine.recording()?engine.recordingMs(now)/1000:demo.example.present?(now-demo.began)/1000:0;
        bool paused=engine.pauseStart!=0;
        if(dirty||shownSec!=secs||lastPause!=paused){
            shownSec=secs;lastPause=paused;
            RECT r=orbitRect();
            if(panelVisible)InvalidateRect(hwnd,&r,FALSE);
        }
    }
#include "pages.inc"
    int maxScroll()const{return showing?0:std::max(0,u(fullHeight())-visible());}
    RECT thumb()const{
        if(showing)return {};
        int view=visible(),full=u(fullHeight()),rail=std::max(0,view-u(8));
        if(view>=full || rail<1)return {};
        int len=std::min(rail,std::max(u(28),MulDiv(rail,view,full)));
        int top=u(4)+MulDiv(scroll,rail-len,full-view);
        return {width()-u(10),top,width()-u(4),top+len};
    }
    int hit(POINT pt)const{
        if(showing)return -1;
        RECT r{};GetClientRect(hwnd,&r);
        if(!PtInRect(&r,pt))return -1;
        if(page){
            if(pt.x<u(15)||pt.x>=width()-u(15))return -1;
            for(size_t i=0;i<rows.size();i++){auto& e=rows[i];
                if(e.input()&&pt.y>=u(e.y)-scroll&&pt.y<u(e.y+e.h)-scroll)return int(i);}
            return -1;
        }
        for(int id=0;id<Count;id++)if(PtInRect(&btn[id],pt))return id;
        return -1;
    }
    void cancelInput(){
        pressed=dragOffset=hover=-1;
        if(GetCapture()==hwnd)ReleaseCapture();
    }
    void layout(){
        if(!hwnd)return;
        // During a move between monitors Qt can resize before the DPI transition.
        double dpi=std::max(1.0,GetDpiForWindow(hwnd)/96.0);
        scale=std::min(dpi,std::max(0.60,width()/306.0));
        scroll=std::clamp(scroll,0,maxScroll());
        int W=width(), pad=u(15), gap=u(8), half=(W-2*pad-gap)/2;
        auto place=[&](int id,int x,int y,int w,int h){
            if(id!=Arm && id<LiveTimer)y+=timerSpace;
            btn[id]={x,u(y)-scroll,x+std::max(0,w),u(y+h)-scroll};
        };
        place(Arm,W-pad-u(86),14,u(86),30);
        place(LiveTimer,pad,171,W-2*pad-u(151),28);
        place(TryRaid,W-pad-u(145),171,u(70),28);
        place(TryKey,W-pad-u(69),171,u(69),28);
        place(MixPanel,pad,205,half,31);place(HistoryPanel,pad+half+gap,205,half,31);
        place(ReportLink,pad,241,half,31);place(LastLink,pad+half+gap,241,half,31);
        place(Preview,pad,106,W-2*pad,28);
        for(int i=0;i<4;i++)place(Finder+i,pad+(i%2)*(half+gap),168+(i/2)*42,half,35);
        place(Keys,pad,260,W-2*pad,29);
        place(LowerMin,W-pad-u(112),297,u(28),28);
        place(RaiseMin,W-pad-u(28),297,u(28),28);
        place(LessTail,W-pad-u(112),339,u(28),28);
        place(MoreTail,W-pad-u(28),339,u(28),28);
        place(Custom,pad,407,half,34);
        place(Archon,pad+half+gap,407,half,34);
        place(Detect,W-pad-u(93),378,u(93),26);
        place(Output,pad,447,W-2*pad,36);
        place(Browse,pad,535,W-2*pad,33);
        place(Support,pad,611+timerSpace,W-2*pad,31);
        place(Daily,pad,648+timerSpace,half,29);
        place(CheckUpdate,pad+half+gap,648+timerSpace,half,29);
        place(UpdateAction,pad,683+timerSpace,W-2*pad,30);
        redraw();
    }
    void moveScroll(int v){
        int next=std::clamp(v,0,maxScroll());
        if(scroll==next)return;
        pressed=hover=-1;
        scroll=next;layout();
    }
    void nextControl(bool back){
        if(page){
            if(rows.empty())return;
            do{focusId=(focusId+(back?-1:1)+int(rows.size()))%int(rows.size());}while(!rows[focusId].input());
            tabFocus=true;auto& e=rows[focusId];if(u(e.y)<scroll)moveScroll(u(e.y-5));
            if(u(e.y+e.h)>scroll+visible())moveScroll(u(e.y+e.h+5)-visible());redraw();return;
        }
        constexpr int order[]={Arm,LiveTimer,TryRaid,TryKey,MixPanel,HistoryPanel,ReportLink,LastLink,Preview,Finder,Normal,Heroic,Mythic,Keys,
            LowerMin,RaiseMin,LessTail,MoreTail,Custom,Archon,Detect,Output,Browse,Support,Daily,CheckUpdate,UpdateAction};
        static_assert(std::size(order)==Count);
        int i=0;
        while(i<Count && order[i]!=focusId)++i;
        focusId=order[i==Count?(back?Count-1:0):(i+(back?Count-1:1))%Count];
        tabFocus=true;
        auto b=btn[focusId];
        if(b.top<0)moveScroll(scroll+b.top-u(6));
        else if(b.bottom>visible())moveScroll(scroll+b.bottom-visible()+u(6));
        redraw();
    }
    void paint(HDC dc){
        int W=width(),pad=u(15),gap=u(8),half=(W-pad*2-gap)/2;
        const auto& r=engine.rules;
        auto text=[&](const wstring &s,int x,int y,int w,int h,int sz,int c,int b=400,UINT align=DT_LEFT){
            label(dc,s,x,u(y),w,u(h),u(sz),c,b,align);
        };
        auto dot=[&](int x,int y,int rad,int c){box(dc,x-u(rad),u(y-rad),u(rad*2),u(rad*2),u(rad),c);};
        logo(dc,pad,u(12),u(34),0x2bc7b6);
        text(L"RaidLens",pad+u(44),8,W-u(175),26,19,txt,700);
        bool update=updater.available();
        text(update?L"UPDATE   /   "+wide(updater.offer->tag):L"ORBIT   /   "+wide(updates::version),
             pad+u(45),31,W-u(175),16,10,update?amber:muted,600);
        drawEncounter(dc,mono());
        int saved=SaveDC(dc);
        OffsetViewportOrgEx(dc,0,u(timerSpace),nullptr);
        int tone=dim;wstring title=L"Automation off";
        wstring sub=wide(engine.note);
        auto status=watcher.status.load();
        if(r.enabled){
            if(engine.busy()){
                tone=engine.state==State::Preview?violet:0xff6e80;
                title=engine.state==State::Preview?L"Previewing":engine.state==State::Starting?L"Starting recording":
                      engine.state==State::Stopping?L"Stopping recording":L"Recording";
                sub=wide(engine.current.title());
                if(engine.due && engine.state!=State::Stopping)title=L"Finishing pull";
            }else if(!r.preview && conflict){
                title=L"Live recording blocked";tone=amber;sub=L"Turn off WoWOBSAutoClip before rollout.";
            }else if(!r.mask && !r.keys){
                title=L"No rules selected";tone=amber;sub=L"Select a raid difficulty or Mythic+.";
            }else if(status==FileState::Missing || status==FileState::Error){
                title=L"Check the Logs folder";tone=amber;sub=L"Choose a readable WoW Logs folder below.";
            }else if(status!=FileState::Reading){
                title=L"Waiting for a combat log";tone=amber;sub=L"Enable combat logging in WoW.";
            }else{
                title=r.preview?L"Preview active":L"Watching combat log";tone=r.preview?violet:green;
            }
        }else sub=engine.busy()?L"Waiting for OBS to stop":L"Recording rules are paused.";
        if(engine.attempts>=3){title=L"Check OBS recording";tone=amber;sub=L"OBS has not confirmed the stop.";}
        if(!settings.saved){tone=amber;title=L"Settings could not be saved";}
        if(flash>mono())sub=L"Finish this pull before changing mode.";
        box(dc,pad,u(56),W-pad*2,u(47),u(8),panel,line);
        dot(pad+u(15),72,4,tone);
        text(title,pad+u(27),61,W-2*pad-u(35),19,13,tone,600);
        text(sub,pad+u(12),79,W-2*pad-u(24),19,12,muted);
        text(L"RAID DIFFICULTIES",pad,141,half+u(12),21,11,muted,700);
        int selected=0;for(int i=0;i<4;i++)selected+=(r.mask>>i)&1;
        text(std::to_wstring(selected)+L" of 4",W-pad-u(58),141,u(58),21,12,dim,400,DT_RIGHT);
        box(dc,pad,u(250),W-2*pad,1,0,line);
        auto step=[&](int y,const wstring& name,const wstring& value,int c){
            text(name,pad,y,W-2*pad-u(121),34,13,c,600);
            box(dc,W-pad-u(115),u(y),u(118),u(34),u(8),panel,line);
            text(value,W-pad-u(85),y,u(59),33,14,c,600,DT_CENTER);
        };
        step(294,L"Minimum key level",L"+"+std::to_wstring(r.minimum),r.keys?txt:dim);
        step(336,L"Stop delay",std::to_wstring(r.grace)+L" s",txt);
        box(dc,pad,u(375),W-2*pad,1,0,line);
        text(L"VIDEO DESTINATION",pad,380,W-u(145),21,11,muted,700);
        wstring hint=settings.archon?L"New recordings only   /   MP4 + metadata":
            settings.customDir.empty()?L"OBS only   /   No Archon replays":L"Copy only   /   No Archon replays";
        if(finding)hint=L"Looking for Archon Retail recordings...";
        else if(settings.archon && settings.archonDir.empty())hint=L"Choose the Archon folder above";
        if(!notice.empty())hint=notice;
        text(hint,pad,485,W-2*pad,23,12,notice.empty()?muted:amber);
        text(L"COMBAT LOG FOLDER",pad,511,W-pad*2,21,11,muted,700);
        box(dc,pad,u(579),W-2*pad,1,0,line);
        text(L"VIDEO ENCODER",pad,583,W-u(181),23,11,muted,700);
        const wchar_t* states[]={L"Idle",L"Streaming only",L"Recording only",L"Shared encoder",L"Dedicated encoder",L"Unknown"};
        int ec=encoding==Encoding::Shared?green:encoding==Encoding::Dedicated?amber:
            encoding==Encoding::Idle?dim:0x8bbfff;
        text(states[int(encoding)],W-pad-u(140),583,u(140),23,12,ec,600,DT_RIGHT);
        RestoreDC(dc,saved);
    }
    void drawButton(int id,HDC dc,int w,int h,UINT state){
        const auto &r=engine.rules;
        RECT rect{0,0,w,h};
        auto fill=CreateSolidBrush(ink(id>=LowerMin && id<=MoreTail?panel:bg));FillRect(dc,&rect,fill);DeleteObject(fill);
        bool press=state&ODS_SELECTED,hot=state&ODS_HOTLIGHT,focus=(state&ODS_FOCUS)&&!(state&ODS_NOFOCUSRECT);
        auto toggle=[&](int x,bool on){
            int y=(h-u(20))/2;
            box(dc,x,y,u(36),u(20),u(10),on?purple:0x484d5e);
            box(dc,x+u(on?19:3),y+u(3),u(14),u(14),u(7),txt);
        };
        auto checkMark=[&](int x,bool on){
            int y=(h-u(16))/2;
            box(dc,x,y,u(16),u(16),u(5),on?purple:0x181a21,on?violet:0x697084);
            if(on){stroke(dc,x+u(4),y+u(8),x+u(7),y+u(11),txt,float(1.8*scale));
                stroke(dc,x+u(7),y+u(11),x+u(12),y+u(5),txt,float(1.8*scale));}
        };
        if(id==Arm){
            label(dc,r.enabled?L"On":L"Off",0,0,w-u(44),h,u(13),r.enabled?violet:muted,600,DT_RIGHT);
            toggle(w-u(37),r.enabled);
        }else if(id==Daily){
            checkMark(u(1),settings.daily);
            label(dc,names[id],u(24),0,w-u(24),h,u(12),settings.daily?txt:muted,550);
        }else if(id==CheckUpdate||id==UpdateAction){
            bool action=id==UpdateAction,ready=action&&updater.available();
            box(dc,0,0,w,h,u(7),press?0x254549:hot?line:ready?0x153833:panel,ready?0x286064:line);
            label(dc,action?updater.label():wstring(names[id]),u(3),0,w-u(6),h,u(12),
                  updater.busy()?dim:ready?violet:txt,600,DT_CENTER);
        }else if(id==Support){
            box(dc,0,0,w,h,u(7),press?0x493a29:hot?0x372e24:0x241f1d,hot?amber:0x504232);
            int x=w/2-u(69),y=h/2;
            box(dc,x+u(8),y-u(4),u(7),u(7),u(3),amber);
            box(dc,x,y-u(5),u(11),u(10),u(3),amber);
            stroke(dc,x-u(1),y+u(7),x+u(12),y+u(7),amber,float(1.2*scale));
            label(dc,names[id],u(22),0,w-u(22),h,u(12),amber,600,DT_CENTER);
        }else if(id>=MixPanel){
            bool sub=id==MixPanel||id==HistoryPanel;
            box(dc,0,0,w,h,u(7),press?0x254549:hot?line:sub?0x152f34:panel,sub?0x286064:line);
            label(dc,names[id],u(2),0,w-u(4),h,u(12),sub?violet:txt,600,DT_CENTER);
        }else if(id==LiveTimer){
            checkMark(u(1),settings.liveTimer);
            label(dc,L"Live timer",u(24),0,w-u(24),h,u(13),txt,500);
        }else if(id==TryRaid||id==TryKey){
            bool active=demo.example.present && demo.example.key()==(id==TryKey);
            bool available=!engine.rules.enabled && !engine.busy() && !tracker.live.active();
            box(dc,0,0,w,h,u(7),active?0x16463d:hot&&available?line:panel,active?violet:line);
            label(dc,active?L"Stop test":names[id],0,0,w,h,u(12),active?violet:available?txt:dim,550,DT_CENTER);
        }else if(id==Preview){
            checkMark(u(1),r.preview);
            label(dc,L"Preview only",u(24),0,w-u(128),h,u(13),txt,500);
            label(dc,r.preview?L"No recording":L"Live control",w-u(108),0,u(108),h,u(12),r.preview?muted:amber,400,DT_RIGHT);
        }else if(id>=Finder && id<=Mythic){
            bool on=r.mask&(1<<(id-Finder));
            box(dc,0,0,w,h,u(8),press?0x21524c:on?0x163535:hot?line:panel,on?0x28998e:line);
            checkMark(u(10),on);
            label(dc,names[id],u(35),0,w-u(39),h,u(14),on?txt:muted,600);
        }else if(id==Keys){
            label(dc,L"Mythic+",0,0,w-u(50),h,u(16),txt,600);
            toggle(w-u(37),r.keys);
        }else if(id==Custom||id==Archon){
            bool on=(id==Archon)==settings.archon;
            box(dc,0,0,w,h,u(8),on?0x163535:hot?line:panel,on?0x28998e:line);
            box(dc,u(11),h/2-u(7),u(14),u(14),u(7),on?purple:0x181a21,on?violet:0x697084);
            if(on)box(dc,u(15),h/2-u(3),u(6),u(6),u(3),txt);
            label(dc,names[id],u(32),0,w-u(35),h,u(13),on?txt:muted,600);
        }else if(id==Detect){
            label(dc,settings.archon?L"Auto-detect":L"Reset to OBS",0,0,w,h,u(12),violet,600,DT_RIGHT);
        }else if(id==Browse || id==Output){
            box(dc,0,0,w,h,u(8),press?line:panel,line);
            wstring path=id==Browse?settings.folder:settings.destination();
            if(path.empty())path=settings.archon?L"Choose Archon folder...":L"OBS default";
            label(dc,path,u(10),0,w-u(44),h,u(12),muted,400,DT_LEFT|DT_PATH_ELLIPSIS);
            label(dc,L"\u2026",w-u(32),-u(3),u(28),h,u(20),violet,700,DT_CENTER);
        }else{
            if(press||hot)box(dc,0,0,w,h,u(6),press?purple:line);
            int x=w/2,y=h/2;
            stroke(dc,x-u(5),y,x+u(5),y,txt,float(1.6*scale));
            if((id-LowerMin)%2)stroke(dc,x,y-u(5),x,y+u(5),txt,float(1.6*scale));
        }
        if(focus){SetTextColor(dc,RGB(255,255,255));DrawFocusRect(dc,&rect);}
    }
    void browse(bool output){
        IFileOpenDialog *dlg=nullptr;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dlg))))return;
        DWORD flags=0;dlg->GetOptions(&flags);
        dlg->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
        dlg->SetTitle(L"Choose World of Warcraft\\_retail_\\Logs");
        IShellItem *item=nullptr;
        if(output)dlg->SetTitle(settings.archon?L"Choose the Archon output folder or its warcraft-live folder":L"Choose or paste a video folder");
        auto current=output?settings.destination():settings.folder;
        if(!current.empty() && SUCCEEDED(SHCreateItemFromParsingName(current.c_str(),nullptr,IID_PPV_ARGS(&item)))){
            dlg->SetFolder(item);item->Release();
        }
        choosing=true;
        if(SUCCEEDED(dlg->Show(hwnd)) && SUCCEEDED(dlg->GetResult(&item))){
            PWSTR path=nullptr;
            if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){
                wstring pick(path);CoTaskMemFree(path);
                if(!output){
                    settings.folder=pick;
                    tracker={};demo={};updateWatch(true);
                }else if(!local(pick))notice=L"Choose a local drive folder";
                else if(settings.archon){
                    auto dir=retailFolder(pick);
                    auto attr=GetFileAttributesW(dir.c_str());
                    if(attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY))notice=L"Check your Archon folder";
                    else{settings.archonDir=dir;settings.automatic=false;notice.clear();}
                }else{settings.customDir=pick;notice.clear();}
            }
            item->Release();
        }
        choosing=false;dlg->Release();
    }
    // The OBS hotkey must work even when an auxiliary page owns the hit regions.
    void toggleAutomation(){
        if(closing || choosing)return;
        auto &r=engine.rules;
        if(r.enabled)engine.disarm(mono());
        else{
            if(engine.busy())return; // Wait for the current stop to finish.
            conflict=legacyRunning();
            r.enabled=true;engine.note="Waiting for the next pull";
            demo={};armedAt=utc();
        }
        updateWatch();syncView();
        r.normalize();settings.save(r);redraw();
        if(page)banner(r.enabled?L"RaidLens automation on":L"RaidLens automation off");
    }
    bool updateBusy(){
        if(closing||engine.busy()||tracker.live.active()||demo.example.present||converter.active||finding||
           modal||choosing||(api.active&&api.active())||(api.streaming&&api.streaming()))return true;
        std::lock_guard guard(worker.lock);
        return worker.exporting||!worker.jobs.empty();
    }
    void updateClick(int id){
        if(id==Daily){
            settings.daily=!settings.daily;
            if(!settings.daily&&updater.status==updates::Status::Checking)updater.interrupt();
            settings.save(engine.rules);redraw();return;
        }
        if(updater.busy())return;
        if(id==UpdateAction&&!updater.available()){
            if(!launch(hwnd,updates::releases))banner(L"Could not open GitHub");
            return;
        }
        if(updateBusy()){banner(L"Updates wait until OBS is idle");return;}
        if(id==UpdateAction&&updater.status==updates::Status::Ready){
            auto directory=updater.saved.parent_path();
            std::error_code ec;
            if(!fs::is_regular_file(updater.saved,ec)){
                updater.saved.clear();updater.status=updates::Status::Available;
                banner(L"ZIP moved. Download again if needed.");return;
            }
            if(!launch(hwnd,directory.wstring()))banner(L"Open your Downloads folder");
            else banner(L"Exit OBS, unzip and run Install.cmd");
            return;
        }
        updater.start(id==UpdateAction);
        redraw();
    }
    void click(int id){
        auto &r=engine.rules;
        if(closing)return;
        if(page){clickPage(id);return;}
        if(id<0||id>=Count)return;
        if(id>=Daily){updateClick(id);return;}
        if(id==Support){
            if(!openSupport(hwnd,supportUrl))banner(L"Could not open your default browser");
            return;
        }
        if(id==MixPanel||id==HistoryPanel){changePage(id==MixPanel?1:2);return;}
        if(id==ReportLink||id==LastLink){shortcuts(id==ReportLink);return;}
        if(id==TryRaid||id==TryKey){
            if(!r.enabled && !engine.busy() && !tracker.live.active()){demo.toggle(id==TryKey,mono());inspecting=false;}
            else if(r.enabled && !engine.busy()){engine.note="Switch automation off to run a demo";previous.clear();}
            syncView();
            redraw();return;
        }
        if(id==LiveTimer){
            settings.liveTimer=!settings.liveTimer;
            tracker={};demo={};updateWatch();syncView();
            settings.save(r);redraw();return;
        }
        if(finding && id>=Custom)return;
        if(engine.busy() && (id==Preview||id>=Browse)){flash=mono()+2300;redraw();return;}
        if(choosing)return;
        if(id==Arm){toggleAutomation();return;}
        if(id==Preview){r.preview=!r.preview;conflict=legacyRunning();}
        else if(id>=Finder && id<=Mythic)r.mask^=1<<(id-Finder);
        else if(id==Keys)r.keys=!r.keys;
        else if(id==LowerMin)--r.minimum;
        else if(id==RaiseMin)++r.minimum;
        else if(id==LessTail)--r.grace;
        else if(id==MoreTail)++r.grace;
        else if(id==Browse || id==Output)browse(id==Output);
        else if(id==Custom){settings.archon=false;notice.clear();}
        else if(id==Detect && !settings.archon){settings.customDir.clear();notice.clear();}
        else if(id==Archon || id==Detect){
            settings.archon=true;notice.clear();
            if(id==Detect||settings.automatic||settings.archonDir.empty()){
                settings.automatic=true;
                settings.archonDir.clear();
                worker.submit();finding=true;
            }
        }
        r.normalize();settings.save(r);redraw();
    }
    std::optional<Event> identityEvent;
    i64 identityAt=0;
    void pulse(){
        if(closing)return;
        if(!msg.empty()&&mono()>msgUntil){msg.clear();redraw();}
        if(converter.active)converter.hold=engine.busy()||tracker.live.active()||api.active();
        if(converter.poll(front.history))nextPage=0;
        bool historyChanged=front.history.pulse(settings.archon?settings.archonDir:L"",mono(),page==2&&panelVisible);
        if(panelVisible&&!modal&&pressed<0&&page&&(historyChanged||mono()>=nextPage)){
            nextPage=mono()+(page==3&&converter.active?400:1250);
            if(page==1)front.studio.refresh();
            buildRows();redraw();
        }
        bool dirty=false,save=false;
        if((panelVisible||engine.busy())&&mono()>=nextEncoder){
            nextEncoder=mono()+1000;
            auto next=encoderStatus();
            if(encoding!=next){encoding=next;dirty=true;}
        }
        {
            std::lock_guard guard(worker.lock);
            if(worker.detected){
                finding=false;settings.archonDir=std::move(*worker.detected);worker.detected.reset();
                // A pull can start between selecting Archon and this UI tick.
                // Never redirect a custom job or replace a resolved destination.
                front.folderDetected(settings.archonDir);
                notice=settings.archonDir.empty()?L"Not found - browse to warcraft-live":L"Archon ready   /   New recordings only";
                save=dirty=true;
            }
            if(!worker.message.empty()){notice.swap(worker.message);worker.message.clear();dirty=true;}
        }
        if(save)settings.save(engine.rules);
        if(dirty)redraw();

        auto now=mono(),wall=utc();
        if(ended.exchange(false))engine.stopped();
        if(engine.rules.enabled && now>=check){
            check=now+2000;bool prev=conflict; conflict=legacyRunning();
            if(prev!=conflict)redraw();
        }
        bool changed=false;
        bool oldDemo=demo.example.present,oldLive=tracker.live.active();
        for(auto &e:watcher.drain()){
            auto &db=front.history;
            if(e.kind!=Kind::Death){
                if(e.kind==Kind::Raid||e.key()){
                    if(e.key()||*tierName(e.difficulty)){identityEvent=e;identityAt=now+2200;}
                }
                if((e.kind==Kind::RaidEnd||e.kind==Kind::KeyEnd)&&identityEvent){
                    if(db.active==identityEvent->stamp)db.identify(*identityEvent);
                    identityEvent.reset();
                }
                db.track(e,wall);nextPage=0;
            }
            if(settings.liveTimer){
                tracker.event(e,now,wall);
                if(tracker.live.active())demo={};
                changed=true;
            }
            // An event queued while only the clock was watching cannot arm recording.
            if(engine.rules.enabled && (e.kind==Kind::Reset || e.stamp>=armedAt))
                engine.event(e,now,wall);
        }
        if(identityAt&&now>=identityAt&&identityEvent){front.history.identify(*identityEvent);identityAt=0;}
        tracker.tick(now,watcher.last.load());demo.tick(now);
        if(oldDemo!=demo.example.present || oldLive!=tracker.live.active())redraw();
        engine.tick(now,wall,watcher.last.load());
        if(converter.active&&(engine.busy()||tracker.live.active()))converter.hold=true;
        refreshClock(now,changed||historyChanged);
        if(updater.busy()){
            if(updateBusy())updater.interrupt();
            if(updater.poll(now,wall)){
                if(updater.error)banner(L"Update check time could not be saved");
                else if(updater.status==updates::Status::Ready)banner(L"Verified ZIP saved to Downloads");
                else if(updater.status==updates::Status::DownloadFailed)banner(L"Check connection and Downloads folder");
                redraw();
            }
        }else if(settings.daily&&updater.due(now,wall)){
            updater.next=now+60000;
            if(!updateBusy()){updater.start();redraw();}
        }
        if(front.mixFailure&&engine.state==State::Live){
            engine.finish(now,true);notice=L"Audio conflict - stopping RaidLens recording";
        }
        if(previous!=engine.note || oldState!=engine.state || oldFile!=watcher.status.load() || (flash && now>=flash)){
            previous=engine.note;oldState=engine.state;oldFile=watcher.status.load();
            if(flash && now>=flash)flash=0;
            redraw();
        }
    }
    // WM_PAINT, snapshots and the post-resize pass all use the same complete frame.
    void frame(HDC dc){
        int w=width(),h=visible();
        if(!dc || w<1 || h<1)return;
        int saved=SaveDC(dc);
        if(!saved)return;
        RECT r{0,0,w,h};
        SetDCBrushColor(dc,ink(bg));
        FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
        if(w<u(185)){RestoreDC(dc,saved);return;}
        if(showing){orbit(dc,mono());RestoreDC(dc,saved);return;}
        if(page)drawPage(dc);
        else{
        OffsetViewportOrgEx(dc,0,-scroll,nullptr);
        paint(dc);
        OffsetViewportOrgEx(dc,0,scroll,nullptr);
        for(int id=0;id<Count;id++){
            RECT b=btn[id];
            if(b.bottom<=0 || b.top>=h || b.right<=b.left)continue;
            auto sub=SaveDC(dc);
            if(!sub)continue;
            IntersectClipRect(dc,b.left,b.top,b.right,b.bottom);
            OffsetViewportOrgEx(dc,b.left,b.top,nullptr);
            UINT state=(hover==id?ODS_HOTLIGHT:0) |
                       (pressed==id && hover==id?ODS_SELECTED:0) |
                       (tabFocus && focusId==id && GetFocus()==hwnd?ODS_FOCUS:0);
            drawButton(id,dc,b.right-b.left,b.bottom-b.top,state);
            RestoreDC(dc,sub);
        }
        }
        if(!msg.empty()&&mono()<msgUntil){
            int y=h-u(42);
            box(dc,u(10),y,w-u(22),u(36),u(8),0x1b4942,violet);
            label(dc,msg,u(17),y,w-u(36),u(36),u(12),txt,550,DT_CENTER);
        }
        auto bar=thumb();
        if(bar.bottom>bar.top)
            box(dc,bar.left,bar.top,bar.right-bar.left,bar.bottom-bar.top,u(3),dragOffset>=0?violet:0x545a6b);
        RestoreDC(dc,saved);
    }
    void present(HWND h){
        PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);
        int w=width(),v=visible();
        try{
            if(dc && w>0 && v>0){
                auto r=ps.rcPaint;bool shown=false;
                if(buffer.fit(dc,w,v)){
                    auto saved=SaveDC(buffer.dc);
                    if(saved){
                        try{
                            IntersectClipRect(buffer.dc,r.left,r.top,r.right,r.bottom);
                            frame(buffer.dc);
                            shown=BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,buffer.dc,r.left,r.top,SRCCOPY)!=FALSE;
                        }catch(...){RestoreDC(buffer.dc,saved);throw;}
                        RestoreDC(buffer.dc,saved);
                    }
                }
                if(!shown)frame(dc);
                if(!paintLogged && IsWindowVisible(h)){
                    paintLogged=true;
                    if(api.log)api.log(300,"[RaidLens] Dock content painted: %dx%d",w,v);
                }
            }
        }catch(...){if(api.log)api.log(100,"[RaidLens] Frame failed");}
        EndPaint(h,&ps);
    }
    void initialize(){
        settings.load(engine.rules);
        updater.init(settings.file,mono());
        front.studio.init(settings.file);front.history.init(settings.file);
        if(settings.archon && settings.automatic){
            settings.archonDir.clear();worker.submit();finding=true;
        }
        conflict=legacyRunning();layout();
        armedAt=utc();updateWatch();
        SetTimer(hwnd,1,125,nullptr);
    }
    LRESULT handle(HWND h,UINT msg,WPARAM w,LPARAM l){
        switch(msg){
        case AutomationHotkey::message:toggleAutomation();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_WINDOWPOSCHANGING:{
            auto p=reinterpret_cast<WINDOWPOS*>(l);
            if(!(p->flags&SWP_NOSIZE))p->flags|=SWP_NOCOPYBITS;
            break;}
        case WM_MOVE:settleAt=mono()+90;break;
        case WM_SIZE:case WM_DPICHANGED_AFTERPARENT:case WM_DISPLAYCHANGE:
            cancelInput();layout();settleAt=mono()+90;return 0;
        case WM_SHOWWINDOW:
            panelVisible=false;cancelInput();if(!w){buffer.reset();backdrop.reset();}
            if(w){layout();settleAt=mono()+90;}
            break;
        case WM_MOUSEMOVE:{
            POINT pt{SHORT(LOWORD(l)),SHORT(HIWORD(l))};
            if(!tracking){
                TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,h,0};
                tracking=TrackMouseEvent(&e)!=FALSE;
            }
            if(dragOffset>=0){
                auto b=thumb();int travel=visible()-u(8)-(b.bottom-b.top);
                if(travel>0)moveScroll(MulDiv(int(pt.y)-dragOffset-u(4),maxScroll(),travel));
            }else if(int now=hit(pt);now!=hover){hover=now;redraw();}
            return 0;}
        case WM_MOUSELEAVE:tracking=false;hover=-1;redraw();return 0;
        case WM_LBUTTONDOWN:{
            if(showing){SetFocus(h);inspect();return 0;}
            if(inspecting&&!page && SHORT(HIWORD(l))+scroll>=u(54)&&SHORT(HIWORD(l))+scroll<u(166)){inspect();return 0;}
            POINT pt{SHORT(LOWORD(l)),SHORT(HIWORD(l))};
            SetFocus(h);tabFocus=false;
            if(maxScroll() && pt.x>=width()-u(14)){
                auto b=thumb();
                if(pt.y<b.top)moveScroll(scroll-visible()+u(24));
                else if(pt.y>=b.bottom)moveScroll(scroll+visible()-u(24));
                else{dragOffset=pt.y-b.top;SetCapture(h);}
            }else{
                focusId=pressed=hover=hit(pt);
                if(pressed>=0)SetCapture(h);
            }
            redraw();return 0;}
        case WM_LBUTTONUP:{
            int id=pressed,over=hit({SHORT(LOWORD(l)),SHORT(HIWORD(l))});
            cancelInput();hover=over;
            if(id>=0 && id==over)click(id);
            redraw();return 0;}
        case WM_CANCELMODE:case WM_CAPTURECHANGED:case WM_KILLFOCUS:
            cancelInput();redraw();break;
        case WM_GETDLGCODE:return DLGC_WANTARROWS|DLGC_WANTTAB|DLGC_WANTCHARS;
        case WM_SETFOCUS:if(focusId<0)focusId=Arm;redraw();break;
        case WM_KEYDOWN:
            if(!page&&w==VK_ESCAPE&&subject()&&!(l&(1LL<<30))){inspect();return 0;}
            if(showing)return 0;
            if(page&&w==VK_ESCAPE){changePage(page==3?2:0);return 0;}
            switch(w){
                case VK_TAB:nextControl(GetKeyState(VK_SHIFT)<0);return 0;
                case VK_LEFT:case VK_RIGHT:nextControl(w==VK_LEFT);return 0;
                case VK_SPACE:case VK_RETURN:
                    if(tabFocus && focusId>=0 && !(l&(1LL<<30)))click(focusId);
                    return 0;
                case VK_HOME:moveScroll(0);return 0;
                case VK_END:moveScroll(maxScroll());return 0;
                case VK_UP:case VK_DOWN:moveScroll(scroll+(w==VK_DOWN?1:-1)*u(28));return 0;
                case VK_PRIOR:case VK_NEXT:moveScroll(scroll+(w==VK_NEXT?1:-1)*(visible()-u(24)));return 0;
                case VK_ESCAPE:cancelInput();tabFocus=false;redraw();return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if(showing)return 0;
            wheelRemainder+=GET_WHEEL_DELTA_WPARAM(w)*u(38);
            moveScroll(scroll-wheelRemainder/WHEEL_DELTA);
            wheelRemainder%=WHEEL_DELTA;return 0;
        case WM_TIMER:{
            bool shown=IsWindowVisible(h)!=FALSE;
            if(shown && !panelVisible && !closing){
                nextEncoder=0;
                layout();settleAt=mono()+90;
                if(api.log)api.log(300,"[RaidLens] Dock visible: %dx%d, native child: %s",
                    width(),visible(),(GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD)?"yes":"no");
            }
            panelVisible=shown;
            pulse();
            // Qt can finish moving its host after the native child's last WM_SIZE.
            // Flush once when geometry settles, never continuously while idle.
            if(shown && !closing && settleAt && mono()>=settleAt){
                settleAt=0;
                // On some Qt 6 restores the top-level screen coordinates are
                // applied a second time as a child offset. Our designated
                // native container has no margins or other child controls.
                if(hostWindow&&GetParent(h)==hostWindow&&(GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD)){
                    RECT host{};POINT pt{};
                    if(GetClientRect(hostWindow,&host)&&ClientToScreen(h,&pt)&&ScreenToClient(hostWindow,&pt)
                       &&host.right>0&&host.bottom>0&&(pt.x||pt.y||width()!=host.right||visible()!=host.bottom)){
                        SetWindowPos(h,nullptr,0,0,host.right,host.bottom,
                          SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
                    }
                }
                RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_UPDATENOW);
            }
            return 0;}
        case WM_PRINTCLIENT:frame(reinterpret_cast<HDC>(w));return 0;
        case WM_PRINT:
            if(l&PRF_CLIENT){frame(reinterpret_cast<HDC>(w));return 0;}
            break;
        case WM_PAINT:present(h);return 0;
        case WM_DESTROY:closing=true;updater.shutdown();converter.shutdown();converter.poll(front.history);front.close();KillTimer(h,1);watcher.stop();worker.shutdown();break;
        case WM_NCDESTROY:hwnd=nullptr;SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        Dock *d=reinterpret_cast<Dock*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(m==WM_NCCREATE){
            d=static_cast<Dock*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            d->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)d);
        }
        if(d){
            try{return d->handle(h,m,w,l);}
            catch(...){if(api.log)api.log(100,"[RaidLens] Dock event error");}
        }
        return DefWindowProcW(h,m,w,l);
    }
    bool create(HINSTANCE instance){
        WNDCLASSW cls{};cls.hInstance=instance;cls.lpszClassName=L"RaidLensNativeDockV1";
        cls.style=CS_HREDRAW|CS_VREDRAW;
        cls.lpfnWndProc=proc;cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        if(!CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"RaidLens",
             WS_POPUP|WS_CLIPSIBLINGS|WS_TABSTOP,0,0,360,height,nullptr,nullptr,instance,this))return false;
        initialize();return true;
    }
};
} // namespace rl
