// SPDX-License-Identifier: GPL-2.0-or-later
void drawDial(HDC dc,int x,int y,int radius,double part,int col){
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(float(x),float(y));g.ScaleTransform(radius/64.f,radius/64.f);
    if(part<0){
    Pen track(color(0x255254),3.4f),outline(color(0x285053),.85f);
    g.DrawEllipse(&outline,-63,-63,126,126);
    g.DrawEllipse(&track,-54,-54,108,108);
    Pen fine(color(0x40696a),.7f),coarse(color(0x86bdb8),1.45f);
    for(int i=0;i<60;i++){
        double a=i*6*3.14159265359/180;
        float dx=float(sin(a)),dy=float(-cos(a));
        Pen &tick=i%5?fine:coarse;
        float base=i%5?59:57;
        g.DrawLine(&tick,dx*base,dy*base,dx*61,dy*61);
    }
    return;
    }
    Pen arc(color(col),3.5f);
    arc.SetStartCap(LineCapRound);arc.SetEndCap(LineCapRound);
    float angle=float(std::clamp(part,0.,1.)*360);
    if(angle>0)g.DrawArc(&arc,-54.f,-54.f,108.f,108.f,-90.f,angle);
    float a=angle*3.14159265f/180.f,px=sinf(a)*54,py=-cosf(a)*54;
    SolidBrush halo(color(col)),lamp(color(0xf4fffa));
    g.FillEllipse(&halo,px-4,py-4,8.f,8.f);g.FillEllipse(&lamp,px-2.25f,py-2.25f,4.5f,4.5f);
}

// The live panel has no recording actions. A click or Escape temporarily
// brings back the existing controls, without stopping a recording.
Surface buffer,backdrop;
Artwork art;
bool showing=false,inspecting=false;
i64 viewStamp=0;
bool lastPause=false;
int savedScroll=0;
const Event* subject()const{
    if(engine.busy())return &engine.current;
    if(demo.example.present)return &demo.example.pull;
    return tracker.live.active()?&tracker.live.pull:nullptr;
}
void syncView(){
    auto e=subject();
    i64 stamp=e?e->stamp:0;
    if(stamp!=viewStamp){inspecting=false;viewStamp=stamp;}
    bool next=e&&!inspecting;
    if(showing==next)return;
    if(next&&page)changePage(0);
    if(next)savedScroll=scroll;
    cancelInput();tabFocus=false;focusId=-1;showing=next;
    scroll=next?0:savedScroll;layout();
}
void inspect(){
    if(!subject()||page)return;
    inspecting=!inspecting;syncView();
}
struct Reading {
    wstring title,subtitle,total,clock,mode;
    int tone=dim;
    i64 seconds=0;
    bool running=false;
};
Reading readingAt(i64 now)const{
    Reading out;
    auto e=subject();
    if(!e)return out;
    bool test=demo.example.present&&!engine.busy();
    auto& db=front.history;
    out.title=wide(e->name);
    auto pull=test?8:db.pullFor(e->stamp);
    int count=test?(e->key()?12:27):db.savedFor(*e);
    out.subtitle=e->key()?L"Mythic +"+std::to_wstring(e->level):
        wide(tierName(e->difficulty))+L"   \u00b7   Pull #"+std::to_wstring(pull);
    out.total=std::to_wstring(count)+(count==1?L" saved recording":L" saved recordings");
    out.running=engine.recording()||test;
    out.seconds=test?std::max<i64>(0,now-demo.began)/1000+(e->key()?814:277):engine.recordingMs(now)/1000;
    out.clock=out.running?clockText(out.seconds):L"--:--";
    if(test){out.mode=L"DEMO";out.tone=amber;}
    else if(engine.state==State::Preview){out.mode=L"PREVIEW";out.tone=violet;}
    else if(engine.state==State::Starting){out.mode=L"STARTING";out.tone=amber;}
    else if(engine.pauseStart){out.mode=L"PAUSED";out.tone=amber;}
    else if(engine.state==State::Stopping){out.mode=L"STOPPING";out.tone=amber;}
    else if(engine.recording()){out.mode=L"REC";out.tone=0xff8d99;}
    else {out.mode=L"OFF";out.tone=muted;}
    return out;
}
RECT orbitRect()const{
    int W=width(),H=visible();
    int w=std::max(1,std::min(W,u(555)));
    int h=std::max(1,std::min({H,u(239),int(0.485*w)}));
    int x=(W-w)/2,y=std::min(u(15),(H-h)/2);
    return RECT{x,y,x+w,y+h};
}
void orbit(HDC dc,i64 now){
    auto bounds=orbitRect();
    int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
    if(w<64||h<28)return;
    int saved=SaveDC(dc);if(!saved)return;
    OffsetViewportOrgEx(dc,bounds.left,bounds.top,nullptr);
    auto data=readingAt(now);
    double zoom=std::min(w/366.,h/166.);
    bool strip=zoom<.67 && w>275;
    auto px=[&](int v){return std::max(1,int(std::lround(v*zoom)));};
    int cx=w-px(81),cy=h/2,R=px(66),a=0x58e2d1;
    if(strip){
        int size=std::min({u(14),std::max(9,h/4),w/25});
        int right=std::min(w/3,size*9);
        label(dc,data.title,6,0,w-right-8,h/3,size+1,txt,700);
        label(dc,data.subtitle,6,h/3,w-right-8,h/3,size,a,600);
        label(dc,data.total,6,2*h/3,w-right-8,h/3,size,muted,500);
        label(dc,data.mode,w-right,0,right,h/2,size,data.tone,700,DT_CENTER);
        label(dc,data.clock,w-right,h/2,right,h/2,size+4,txt,650,DT_CENTER);
        RestoreDC(dc,saved);return;
    }
    bool rebuild=backdrop.w!=w||backdrop.h!=h;
    if(backdrop.fit(dc,w,h)){
        if(rebuild){
            rule(backdrop.dc,0,0,w,h,bg);
            art.draw(backdrop.dc,0,0,w,h,px(14));
            drawDial(backdrop.dc,cx,cy,R,-1,a);
        }
        BitBlt(dc,0,0,w,h,backdrop.dc,0,0,SRCCOPY);
    }
    if(data.running)drawDial(dc,cx,cy,R,double(data.seconds%60)/60.,a);
    auto t=[&](const wstring& v,int x,int y,int span,int height,int font,int col,int weight,UINT align=DT_LEFT){
        label(dc,v,x,(h-px(166))/2+px(y),span,px(height),px(font),col,weight,align);
    };
    int left=px(20),space=cx-R-left-px(10);
    // Wrap long names at word boundaries, shrinking only the title if needed.
    int sz=data.title.size()>25?17:data.title.size()>16?19:25;
    int split=-1;
    if(data.title.size()>13){
        int middle=int(data.title.size()/2);
        for(int i=0;i<int(data.title.size());i++)if(data.title[i]==' '&&(split<0||std::abs(i-middle)<std::abs(split-middle)))split=i;
    }
    if(split>0){
        t(data.title.substr(0,split),left,10,space,26,std::min(20,sz),txt,700);
        t(data.title.substr(split+1),left,35,space,26,std::min(20,sz),txt,700);
    }else t(data.title,left,22,space,40,sz,txt,700);
    t(data.subtitle,left,64,space,22,15,a,600);
    rule(dc,left,(h-px(166))/2+px(101),std::min(space,px(166)),1,0x31505a);
    int x=left,y=(h-px(166))/2+px(120);
    stroke(dc,x,y,x+px(6),y,0xb2d0d5);stroke(dc,x+px(6),y,x+px(8),y+px(2),0xb2d0d5);
    box(dc,x,y+px(2),px(16),px(11),px(1),0x112432,0xb2d0d5);
    t(data.total,left+px(24),113,space-px(24),26,13,0xc8dfe4,500);
    if(data.mode==L"REC"){
        box(dc,cx-px(18),cy-px(24),px(7),px(7),px(4),0xff7284);
        t(data.mode,cx-px(6),53,px(40),18,11,data.tone,700);
    }else t(data.mode,cx-px(46),53,px(92),18,11,data.tone,700,DT_CENTER);
    t(data.clock,cx-px(54),70,px(108),37,data.clock.size()>5?22:27,txt,700,DT_CENTER);
    RestoreDC(dc,saved);
}
