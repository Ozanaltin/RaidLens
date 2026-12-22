// SPDX-License-Identifier: GPL-2.0-or-later
// Hidden native dock, private history and simulated remux. An optional second
// argument supplies an actual disposable MKV fixture for an OBS remux pass.
#include "../src/dock.hpp"
#include <cassert>
using namespace rl;
using Item=archive::Item;
static string fakeOut;
static std::atomic_bool inside{false},slow{false};
static void fixture(const fs::path& file){
    auto field=[](uint32_t id,string body){
        string result;
        while(id){result.insert(result.begin(),char(id&255));id>>=8;}
        assert(body.size()<127);return result+char(body.size()|128)+body;
    };
    auto track=field(0x83,"\x01")+field(0x86,"V_MPEG4/ISO/AVC")+field(0x23e383,"\xfe\x50\x2a")+
        field(0xe0,field(0xb0,"\x07\x80")+field(0xba,"\x04\x38"));
    auto info=field(0x1549a966,field(0x4489,string("\x40\xb3\x88\0\0\0\0\0",8)));
    std::ofstream(file,std::ios::binary)<<field(0x1a45dfa3,"")+field(0x18538067,info+field(0x1654ae6b,field(0xae,track)));
    api.make=[](void** task,const char*,const char* out){fakeOut=out;*task=&fakeOut;return true;};
    api.remux=[](void*,Progress progress,void* arg){
        inside=true;
        while(slow){if(!progress(arg,35.f))return false;Sleep(10);}
        std::ofstream out(fs::path(wide(fakeOut)),std::ios::binary);
        out.write("\0\0\0\x80moov",8);out<<string(120,'x');
        out.write("\0\0\x08\0mdat",8);out<<string(2040,'x');
        return progress(arg,100.f);
    };
    api.destroy=[](void*){};
}
static void awaitTask(Dock& d){
    for(int n=0;n<2000&&d.converter.active;n++)Sleep(10);
    assert(!d.converter.active);d.converter.poll(d.front.history);d.buildRows();
}
static void screenshot(Dock& d){
    Surface surface;
    auto dc=GetDC(d.hwnd);assert(surface.fit(dc,400,660));ReleaseDC(d.hwnd,dc);
    d.frame(surface.dc);SelectObject(surface.dc,surface.prior);
    Bitmap image(surface.image,nullptr);CLSID png{};
    CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
    assert(image.Save(L"build\\converter.png",&png,nullptr)==Ok);
    SelectObject(surface.dc,surface.image);
}
static void run(int argc,wchar_t** argv){
    Dock d;
    auto temp=fs::absolute(fs::path("build")/("replay-"+uuid()));
    assert(fs::create_directory(temp));
    auto src=temp/L"video.mkv",root=temp/L"warcraft-live",log=temp/L"WoWCombatLog-fixture.txt";
    if(argc==3)fs::copy_file(argv[2],src);else fixture(src);
    auto media=mkv::inspect(src);
    assert(media.video.width==1920&&media.video.height==1080&&media.video.fps==60);
    auto stamp=[](i64 t){
        std::time_t sec=t/1000;std::tm tm{};localtime_s(&tm,&sec);
        char line[72];std::snprintf(line,sizeof(line),"%d/%d/%04d %02d:%02d:%02d.%03d0  ",
            tm.tm_mon+1,tm.tm_mday,tm.tm_year+1900,tm.tm_hour,tm.tm_min,tm.tm_sec,int(t%1000));
        return string(line);
    };
    i64 t=media.created-75;
    std::ofstream raw(log,std::ios::binary);
    auto event=[&](i64 time,string text){raw<<stamp(time)<<text<<"\r\n";};
    auto roster=[&](i64 start,int count){
        for(int i=1;i<=count;++i){
            auto guid="Player-1-"+to_string(i);
            string line="COMBATANT_INFO,"+guid;
            for(int j=0;j<23;j++)line+=",0";
            event(start+i,line+",62,0");
            event(start+i,"SPELL_CAST_SUCCESS,"+guid+",\"Sample"+to_string(i)+"-Realm\","+(i==1?"0x511":"0x512")+",0x0,0,nil,0,0,123,\"Example\",0");
        }
    };
    event(t,"ENCOUNTER_START,3492,\"Ula'tek\",16,20,3004");roster(t,20);
    event(t+1700,"ENCOUNTER_END,3492,\"Ula'tek\",16,20,0,1700");
    event(t+5000,"CHALLENGE_MODE_START,\"Murder Row\",2813,587,20,[10,9,147]");roster(t+5000,5);
    event(t+7000,"ZONE_CHANGE,2694,\"Harandar\",0");raw.close();
    auto second=temp/L"key.mkv";fs::copy_file(src,second);
    auto h=CreateFileW(second.c_str(),FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,0,nullptr);
    uint64_t ticks=(t+5200+11644473600000LL)*10000;
    FILETIME created{DWORD(ticks),DWORD(ticks>>32)};assert(SetFileTime(h,&created,nullptr,nullptr));CloseHandle(h);
    auto& db=d.front.history;
    Attempt raid{t,t+1700,3492,16,0,"Ula'tek","Sample1-Realm"};raid.movie=raid.original=src.wstring();
    raid.manual=true;raid.link={"abcdefghijklmnop",33};
    Attempt key{t+5000,t+7000,-20,8,0,"Murder Row","Sample1-Realm"};key.movie=key.original=second.wstring();
    auto incomplete=key;incomplete.start+=30000;incomplete.end=0;incomplete.result=-1;
    db.rows={raid,key,incomplete};db.order();
    d.settings.file=(temp/L"settings.ini").wstring();d.settings.folder=temp.wstring();
    d.settings.automatic=false;d.settings.archon=false;d.settings.archonDir=root.wstring();
    d.hwnd=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,400,660,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(d.hwnd);api.active=[](){return false;};
    d.changePage(2);
    auto click=[&](int action){
        auto it=std::find_if(d.rows.begin(),d.rows.end(),[&](auto& r){return r.action==action;});
        assert(it!=d.rows.end());d.clickPage(int(it-d.rows.begin()));
    };
    click(Dock::ConvertOpen);awaitTask(d);
    auto state=d.converter.snapshot();
    assert(state.items.size()==3);
    for(auto& x:state.items)if(!x.reason.empty())fprintf(stderr,"%s\n",utf8(x.reason).c_str());
    assert(state.items[0].state==Item::Review&&state.items[1].state==Item::Ready&&state.items[2].state==Item::Ready);
    assert(!fs::exists(root)&&!d.settings.archon);
    click(Dock::MarkOriginal);assert(d.marked.size()==1&&d.marked.count(t+5000));
    screenshot(d);
    if(argc==2){
        slow=true;assert(d.converter.convert({t}));
        for(int n=0;n<500&&!inside;++n)Sleep(10);assert(inside);
        d.converter.hold=true;d.converter.stop();awaitTask(d);d.converter.hold=false;slow=false;
        assert(fs::is_empty(root));
        for(auto& f:fs::directory_iterator(temp))assert(!f.path().filename().wstring().starts_with(L".raidlens-"));
    }
    d.converter.hold=true;assert(d.converter.convert({t,t+5000,incomplete.start}));
    Sleep(110);assert(d.converter.active);d.converter.hold=false;
    awaitTask(d);state=d.converter.snapshot();
    assert(state.items[1].state==Item::Saved&&state.items[2].state==Item::Saved&&state.total==2);
    assert(db.rows.size()==3&&db.lookup(t)->link==raid.link&&db.lookup(t)->manual);
    assert(db.lookup(t)->original==src.wstring()&&db.lookup(t)->playback()!=src.wstring());
    assert(fs::file_size(src)==media.bytes&&fs::file_size(second)==media.bytes);
    for(auto& x:state.items)if(x.state==Item::Saved){
        auto folder=root/x.stem;
        archive::verifyStage(folder,x.job);
        assert(fs::remove(folder/(x.stem+L".mp4")));
    }
    assert(db.lookup(t)->playback()==src.wstring());
    d.openConverter(t);awaitTask(d);state=d.converter.snapshot();
    assert(state.items.size()==1&&state.items[0].state==Item::Exists);
    assert(!d.converter.convert({t}));
    for(auto& f:fs::directory_iterator(root)){
        assert(fs::remove(f.path()/L"metadata.json"));assert(fs::remove(f.path()));
    }
    assert(fs::remove(root)&&fs::remove(src)&&fs::remove(second)&&fs::remove(log)&&fs::remove(temp));
    DestroyWindow(d.hwnd);d.hwnd=nullptr;
    puts("PASS: history scan, checkbox, missing end, pause/resume, two exports, duplicates, verification, manual links and original fallback.");
}
int wmain(int argc,wchar_t** argv){
    assert(argc==2||argc==3);SetDllDirectoryW(argv[1]);
    assert(LoadLibraryW(join(argv[1],L"obs-frontend-api.dll").c_str()));
    assert(LoadLibraryW(join(argv[1],L"Qt6Widgets.dll").c_str()));
    assert(api.resolve()&&ob.resolve());
    ULONG_PTR token=0;GdiplusStartupInput input;assert(GdiplusStartup(&token,&input,nullptr)==Ok);
    run(argc,argv);GdiplusShutdown(token);
}
