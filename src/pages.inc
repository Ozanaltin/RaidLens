// SPDX-License-Identifier: GPL-2.0-or-later
// Included in Dock. Auxiliary pages share the existing buffered drawing surface.
enum Action {Back=1000,ChooseScene,DefaultAudio,CoverToggle,CoverLock,GroupMenu,Sync,OpenRow,UseSource,
             Current,Recent,ConvertOpen,ConvertAll,ConvertMarked,ScanAgain,CancelExport,MarkOriginal,ReviewOriginal,Section,Description,Message};
struct Row {
    int action,y,h;wstring name,detail;string key;bool checked=false;int color=muted;i64 stamp=0;
    int encounterId=0,difficulty=0;
    bool input()const{return action<Section;}
};
std::vector<Row> rows;
int page=0,pageHeight=0,homeScroll=0;
string group;
wstring msg;
i64 nextPage=0,msgUntil=0;
bool modal=false;
int fullHeight()const{return page?pageHeight:height;}
void banner(const wstring& s){msg=s;msgUntil=mono()+5500;redraw();}
wstring infoLine(const Attempt& a)const{
    auto suffix=a.result==1?(a.diff==8?L"Complete":L"Kill"):a.result==0?(a.diff==8?L"Ended":L"Wipe"):front.history.isActive(a)?L"In progress":L"Incomplete";
    wstring d=suffix;
    if(!a.phase.empty())d+=L"   "+wide(a.phase);
    if(!a.pct.empty())d+=L"   "+wide(a.pct);
    return d;
}
void buildRows(){
    auto& ui=front.studio;auto& db=front.history;
    int y=11;rows.clear();
    auto push=[&](int kind,int h,wstring name,wstring detail=L"",string key="",bool on=false,int col=muted,i64 stamp=0){
        rows.push_back({kind,y,h,std::move(name),std::move(detail),std::move(key),on,col,stamp});y+=h+5;
    };
    if(page==3){
        using Item=archive::Item;
        auto batch=converter.snapshot();bool running=converter.active;
        push(Back,34,L"Convert to Archon",L"Back",{},false,violet);
        auto n=[](size_t count){return std::to_wstring(count);};
        if(running){
            auto prefix=converter.cancel?L"Stopping...":converter.hold?L"Paused for recording":batch.scanning?L"Scanning originals":L"Converting";
            push(Section,23,prefix,n(batch.done)+L" / "+n(batch.total),{},false,green);
            push(Description,22,batch.notice,batch.scanning?L"":n(converter.percent)+L"%",{},false,violet);
            push(CancelExport,34,L"Cancel",L"",{},false,amber);
            push(Description,21,L"Completed replays stay in Archon.");
        }else{
            size_t ready=0,selected=0,review=0,already=0;uint64_t bytes=0;
            for(auto& x:batch.items){
                if(x.state==Item::Ready){
                    ++ready;
                    if(marked.count(x.attempt.start)){++selected;bytes+=x.bytes;}
                }else if(x.state==Item::Review||x.state==Item::Failed)++review;
                else ++already;
            }
            push(Section,21,n(ready)+L" ready   /   "+n(review)+L" review   /   "+n(already)+L" saved");
            push(Description,21,batch.notice,L"",{},false,ready||already?green:amber);
            if(ready){
                if(selected)push(ConvertMarked,36,L"Convert selected ("+n(selected)+L")",diskSize(bytes),{},false,green);
                push(ConvertAll,34,L"Convert all eligible",n(ready),{},false,violet);
            }
            push(ScanAgain,30,L"Scan all recordings",L"Rescan",{},false,violet);
            if(!batch.path.empty())push(Description,20,batch.path);
            if(!batch.items.empty())push(Description,21,L"Originals stay in place. Select rows below.");
            for(int groupIndex=0;groupIndex<3;++groupIndex){
                bool header=false;
                for(auto& x:batch.items){
                    auto& a=x.attempt;
                    int category=x.state==Item::Ready?0:x.state==Item::Review||x.state==Item::Failed?1:2;
                    if(groupIndex!=category)continue;
                    if(!header){push(Section,21,category==0?L"READY":category==1?L"NEEDS REVIEW":L"ARCHON REPLAYS");header=true;}
                    auto detail=category==0?diskSize(x.bytes):category==1?L"Review":x.state==Item::Saved?L"Saved":L"Exists";
                    auto secondary=a.stamp(true);
                    if(category==1)secondary+=L"   "+x.reason;
                    else secondary+=L"   "+infoLine(a);
                    push(category==0?MarkOriginal:ReviewOriginal,50,wide(a.title()),detail,utf8(secondary),
                         category==0&&marked.count(a.start),category==0?green:category==1?amber:muted,a.start);
                }
            }
        }
    }else{
    push(Back,34,page==1?L"Audio & chat cover":L"Attempt history",L"Back",{},false,violet);
    if(page==1){
        wstring title=L"No scene available";
        for(auto &s:ui.info.scenes)if(s.first==ui.info.id)title=s.second;
        push(Section,19,L"OBS SCENE");
        push(ChooseScene,36,title,L"Change",{},false,violet);
        push(Section,21,L"RECORDING AUDIO");
        push(DefaultAudio,34,L"Use OBS default audio",L"",{},!ui.custom(),violet);
        if(ui.custom()) {
            auto n=ui.allowed().size();
            push(Description,21,n?std::to_wstring(n)+L" selected   /   Stream mix preserved":L"Pick sources to enable recording",L"",{},false,n?green:amber);
            if(ui.info.audio.empty())push(Description,22,L"No audio sources in this scene");
            wstring lastGroup=L"***";
            for(auto& a:ui.info.audio){
                if(a.group!=lastGroup){push(Section,20,a.group.empty()?L"SCENE SOURCES":a.group);lastGroup=a.group;}
                push(UseSource,32,a.name,a.status,a.id,ui.selected().count(a.id)!=0,a.status.empty()?muted:amber);
            }
        }else push(Description,21,L"Record with your usual OBS audio tracks.");
        if(!ui.note.empty()||ui.failed)push(Description,22,ui.failed?L"Could not save audio choices":ui.note,L"",{},false,amber);
        push(Section,22,L"CHAT COVER");
        push(CoverToggle,34,L"Stream and recording",L"",{},ui.info.cover,violet);
        push(CoverLock,34,L"Lock position",L"",{},ui.info.locked,violet);
        push(Description,20,L"Drag the cover over chat in the OBS preview.");
        push(Description,20,L"Game chat stays visible on your monitor.");
        if(engine.busy()||api.active())push(Description,20,L"Audio changes unlock between recordings.",L"",{},false,amber);
    }else{
        push(GroupMenu,36,L"Encounter & session",L"Choose",{},false,violet);
        push(ConvertOpen,36,L"Convert to Archon",converter.active?L"Working":L"Open",{},false,green);
        push(Sync,30,L"Refresh Archon matches",L"",{},false,violet);
        {std::lock_guard g(db.lock);if(db.error)push(Description,20,L"Could not save history to disk",L"",{},false,amber);}
        if(db.rows.empty()){
            push(Section,24,L"NO PULLS YET");
            push(Description,22,L"Enable Live timer or recording automation.");
            push(Description,22,L"Select Use Archon to import past replays.");
        }else{
            auto g=group.empty()?db.rows.back().group():group;
            std::vector<const Attempt*> list;
            for(auto it=db.rows.rbegin();it!=db.rows.rend();++it)if(it->group()==g)list.push_back(&*it);
            if(list.empty()){group.clear();buildRows();return;}
            auto& first=*list.back();
            push(Section,21,wide(first.title()),std::to_wstring(list.size())+(list.size()==1?L" pull":L" pulls"),{},false,green);
            push(Description,17,first.player.empty()?L"Waiting for player data":wide(first.player));
            push(Description,17,first.stamp(true)+L"   /   Local time");
            for(auto a:list){
                auto duration=a->end>a->start?clockText((a->end-a->start+500)/1000):L"--:--";
                wstring right=a->link.valid()?L"Log":a->ambiguous?L"Check":L"Pending";
                push(OpenRow,50,L"#"+std::to_wstring(a->pull)+L"    "+a->stamp()+L"    "+duration,
                    right,utf8(infoLine(*a)),false,a->link.valid()?violet:amber,a->start);
                rows.back().encounterId=a->id;rows.back().difficulty=a->diff;
            }
        }
    }
    }
    pageHeight=y+10;
    scroll=std::clamp(scroll,0,maxScroll());
    if(focusId>=int(rows.size()))focusId=-1;
}
void changePage(int which){
    cancelInput();tabFocus=false;focusId=-1;msg.clear();
    if(!page)homeScroll=scroll;
    page=which;scroll=page?0:homeScroll;
    if(page){if(which==1)front.studio.refresh();else if(which==2){if(group.empty())front.history.nextScan=0;}buildRows();}
    layout();
}
void drawPage(HDC dc){
    int pad=u(15),w=width()-2*pad;
    for(size_t i=0;i<rows.size();++i){
        auto &e=rows[i];int y=u(e.y)-scroll,h=u(e.h);if(y+h<0||y>=visible())continue;
        bool hot=hover==int(i)||(tabFocus&&focusId==int(i));
        if(e.action==Description||e.action==Section){
            bool section=e.action==Section;int right=e.detail.empty()?0:u(73);
            label(dc,e.name,pad+u(1),y,w-right,h,u(section?12:12),section?muted:e.color,section?700:400);
            if(right)label(dc,e.detail,pad+w-right,y,right,h,u(12),e.color,600,DT_RIGHT);
            continue;
        }
        bool check=e.action==MarkOriginal||e.action==UseSource||e.action==DefaultAudio||e.action==CoverToggle||e.action==CoverLock;
        int off=check?u(36):u(11),right=e.detail.empty()?0:e.action==UseSource?u(91):u(68);
        box(dc,pad,y,w,h,u(7),e.checked?0x163535:hot?0x303443:panel,hot?violet:e.checked?purple:line);
        if(check){
            int x=pad+u(10),a=y+(h-u(16))/2;
            box(dc,x,a,u(16),u(16),u(4),e.checked?purple:bg,e.checked?violet:dim);
            if(e.checked){stroke(dc,x+u(4),a+u(8),x+u(7),a+u(11),txt);stroke(dc,x+u(7),a+u(11),x+u(12),a+u(5),txt);}
        }
        bool two=e.action==OpenRow||e.action==MarkOriginal||e.action==ReviewOriginal;
        label(dc,e.name,pad+off,y+(two?u(2):0),w-off-right-u(8),two?u(23):h,u(e.action==Back?15:13),txt,e.action==Back?700:550);
        if(two)label(dc,wide(e.key),pad+off,y+u(23),w-off-u(20),u(23),u(12),muted,500);
        if(right)label(dc,e.detail,pad+w-right-u(9),y,right,h,u(12),e.color,600,DT_RIGHT);
    }
}
int menu(const std::vector<std::pair<int,wstring>>& choices){
    if(choices.empty())return 0;
    HMENU m=CreatePopupMenu();if(!m)return 0;
    for(auto& [id,s]:choices){
        auto text=s;size_t pos=0;
        while((pos=text.find(L'&',pos))!=wstring::npos){text.insert(pos,1,L'&');pos+=2;}
        AppendMenuW(m,MF_STRING|(!id?MF_GRAYED:0),id,text.c_str());
    }
    POINT pt{};GetCursorPos(&pt);
    if(tabFocus){pt={u(20),u(52)};ClientToScreen(hwnd,&pt);}
    modal=true;auto id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hwnd,nullptr);modal=false;
    DestroyMenu(m);return id;
}
void openLog(const Link& link,bool report){
    auto dest=link.url(report);
    if(dest.empty()){banner(L"Waiting for Archon. See Attempt history.");return;}
    if(!launch(hwnd,wide(dest)))banner(L"Could not open your default browser");
}
void shortcuts(bool report){
    auto& db=front.history;
    if(report){openLog(db.report(utc()),true);return;}
    if(db.rows.empty()){banner(L"No attempts yet");return;}
    for(auto it=db.rows.rbegin();it!=db.rows.rend();++it){
        if(it->end){
            if(it->link.valid())openLog(it->link,false);
            else{auto g=it->group();changePage(2);group=g;buildRows();banner(L"Pending. Select a pull to paste its link.");}
            return;
        }
    }
    banner(L"Waiting for a matched report");
}
archive::Converter converter;
archive::Converter::Times marked;
bool conversionStarted=false;
static wstring diskSize(uint64_t bytes){
    wchar_t text[40];
    if(bytes>=1000000000)swprintf(text,40,L"%.2f GB",double(bytes)/1e9);
    else swprintf(text,40,L"%.0f MB",std::ceil(double(bytes)/1e6));
    return text;
}
void openConverter(i64 only=0,bool rescan=false){
    if(!converter.active&&(rescan||!conversionStarted||only)){
        marked.clear();if(only)marked.insert(only);
        converter.hold=engine.busy()||tracker.live.active()||api.active();
        conversionStarted=converter.scan(front.history.rows,settings,only);
    }
    changePage(3);
    if(!conversionStarted)banner(L"Could not start scan");
}
void requestConversion(bool all){
    if(converter.active)return;
    auto batch=converter.snapshot();
    archive::Converter::Times chosen;uint64_t bytes=0;
    for(auto& x:batch.items)if(x.state==archive::Item::Ready&&(all||marked.count(x.attempt.start))){
        chosen.insert(x.attempt.start);bytes+=x.bytes;
    }
    if(chosen.empty()){banner(L"Select a ready recording first");return;}
    auto label=std::to_wstring(chosen.size())+(chosen.size()==1?L" recording":L" recordings");
    auto ask=L"Convert "+label+L" to Archon?\n\n"+batch.path+L"\n\nAbout "+diskSize(bytes)+
        L" of additional space. Originals and existing replays will be kept.";
    modal=true;
    int response=MessageBoxW(hwnd,ask.c_str(),L"RaidLens  /  Convert to Archon",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);
    modal=false;
    if(response!=IDYES||closing)return;
    converter.hold=engine.busy()||tracker.live.active()||api.active();
    if(converter.convert(chosen)){marked.clear();scroll=0;focusId=-1;nextPage=0;}
    else banner(L"Rescan before converting");
}
void clickPage(int id){
    if(id<0||id>=int(rows.size()))return;
    auto r=rows[id];auto &ui=front.studio;auto &db=front.history;
    if(r.action==Back){changePage(page==3?2:0);return;}
    if(r.action==ConvertOpen){openConverter();return;}
    if(r.action==ScanAgain){openConverter(0,true);return;}
    if(r.action==CancelExport){converter.stop();nextPage=0;redraw();return;}
    if(r.action==ConvertAll||r.action==ConvertMarked){
        requestConversion(r.action==ConvertAll);buildRows();redraw();return;
    }
    if(r.action==MarkOriginal){
        if(!marked.erase(r.stamp))marked.insert(r.stamp);
        buildRows();redraw();return;
    }
    if(r.action==ReviewOriginal){
        auto state=converter.snapshot();
        for(auto& item:state.items)if(item.attempt.start==r.stamp){
            banner(item.reason.empty()?L"Already exported. Refresh Archon.":item.reason);break;
        }
        return;
    }
    if(r.action==GroupMenu){
        std::set<string> seenGroups;std::vector<string> keys;
        std::vector<std::pair<int,wstring>> choices{{1,L"Follow latest encounter"}};
        for(auto it=db.rows.rbegin();it!=db.rows.rend();++it){
            auto k=it->group();if(!seenGroups.insert(k).second)continue;
            keys.push_back(k);
            choices.emplace_back(int(keys.size()+1),it->stamp(true)+L"   "+wide(it->title())+L"   /   "+wide(it->player));
        }
        // Native menus scroll vertically when they exceed the work area.
        int op=menu(choices);
        if(op){group=op==1?"":keys.at(op-2);scroll=0;}
    }else if(r.action==Sync){
        db.rescan();
        banner(settings.archonDir.empty()?L"Choose the Archon replay folder first":L"Checking for new matches...");
    }else if(r.action==OpenRow){
        auto a=db.exact(r.stamp,r.encounterId,r.difficulty);if(!a)return;
        auto clip=db.reviewClip(*a);
        bool available=!clip.file.empty();
        const wchar_t* playText=available?L"Play recording":clip.conflict?L"Recording path reused":
            (a->movie.empty()&&a->original.empty()?L"No recording saved":L"Recording file missing");
        auto which=menu({{a->link.valid()?1:0,L"Open log"},{a->link.valid()?2:0,L"Copy link"},
            {available?3:0,playText},{archive::originalMKV(*a)?5:0,L"Convert to Archon..."},{4,L"Paste fight link from clipboard"}});
        a=db.exact(r.stamp,r.encounterId,r.difficulty);if(!a)return;
        if(which==1)openLog(a->link,false);
        if(which==2)banner(copyText(hwnd,wide(a->link.url()))?L"Fight link copied":L"Clipboard unavailable");
        if(which==3){
            auto current=db.reviewClip(*a);
            if(current.file.empty()&&current.conflict)banner(L"Recording path reused");
            else if(current.file.empty())banner(L"Recording file missing");
            else if(current.file!=clip.file)banner(L"Recording changed - select again");
            else if(!launch(hwnd,current.file))banner(L"Could not open video player");
        }
        if(which==5){openConverter(r.stamp);return;}
        if(which==4){
            auto l=Link::parse(utf8(clipText(hwnd)));
            if(!l.valid())banner(L"Copy a Warcraft Logs link with a fight ID");
            else if(db.attach(*a,l,true)){db.touch();banner(L"Saved a fixed link for this pull");}
            else banner(L"That fight already belongs to another pull");
        }
    }else{
        if(!ob.ready||ui.file.empty()){banner(L"OBS scene controls unavailable");return;}
        if((engine.busy()||api.active())&&r.action!=CoverLock&&r.action!=CoverToggle){
            banner(L"Change audio between recordings");return;
        }
        if(r.action==ChooseScene){
            std::vector<std::pair<int,wstring>> choices;auto list=ui.info.scenes;
            for(auto &s:list)choices.emplace_back(int(choices.size()+1),s.second);
            if(int i=menu(choices);i&&!engine.busy()&&!api.active())ui.pick(list.at(i-1).first);
        }else if(r.action==DefaultAudio){
            ui.prefs().custom=!ui.custom();ui.prefs().selected=ui.info.id;ui.note.clear();ui.save();
        }else if(r.action==UseSource&&ui.custom())ui.toggle(r.key);
        else if(r.action==CoverToggle||r.action==CoverLock){
            auto status=configureCover(ui,r.action==CoverLock);if(!status.empty())banner(status);
        }
    }
    buildRows();redraw();
}

