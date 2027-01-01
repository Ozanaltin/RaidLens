// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "bridge.hpp"
#include "encounter.hpp"
#include <tuple>
namespace rl {
struct Link {
    string code; int fight=0;
    static bool good(const string& s){return s.size()==16 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==s.npos;}
    bool valid()const{return good(code)&&fight>0;}
    string url(bool report=false)const{
        if(!good(code)||(!report && !valid()))return {};
        return "https://www.warcraftlogs.com/reports/"+code+(report?"":"?fight="+to_string(fight));
    }
    static Link parse(string s){
        for(auto prefix:{"https://www.warcraftlogs.com/reports/","https://warcraftlogs.com/reports/"}){
            if(!s.starts_with(prefix))continue;
            s.erase(0,strlen(prefix));auto code=s.substr(0,16);
            if(!good(code)||s.size()<=16||string("?#").find(s[16])==string::npos)break;
            std::replace(s.begin(),s.end(),'#','&');std::replace(s.begin(),s.end(),'?','&');
            auto at=s.find("&fight=");if(at==s.npos||s.find("&fight=",at+1)!=s.npos)return {};
            at+=7;int id=number(s.substr(at,s.find('&',at)-at));
            if(id>0)return {code,id};
        }
        return {};
    }
    bool operator==(const Link&)const=default;
};
inline bool playable(const wstring& file){
    if(!local(file))return false;
    auto ext=fs::path(file).extension().wstring();for(auto &c:ext)c=towlower(c);
    if(ext!=L".mkv"&&ext!=L".mp4"&&ext!=L".mov"&&ext!=L".flv"&&ext!=L".ts")return false;
    std::error_code ec;return fs::is_regular_file(file,ec);
}
// Use only upload-state lines from the newest Archon diagnostic log.
// A report code helps during live logging. It never manufactures a fight ID.
inline Link liveReport(const wstring& folder){
    if(folder.empty())return {};
    fs::path newest;
    for(auto &e:fs::directory_iterator(folder)){
        auto n=e.path().filename().wstring();
        if(n.starts_with(L"archon-app-")&&n.ends_with(L".log")&&e.path()>newest)newest=e.path();
    }
    if(newest.empty()||fs::file_time_type::clock::now()-fs::last_write_time(newest)>std::chrono::minutes(90))return {};
    std::ifstream f(newest,std::ios::binary|std::ios::ate);if(!f)return {};
    auto n=std::min<std::streamoff>(f.tellg(),1024*1024);if(n<=0)return {};
    f.seekg(-n,std::ios::end);Link current;string line;bool live=false;
    while(getline(f,line)){
        if(line.find("[Uploader] Starting live log operation")!=line.npos){live=true;current={};continue;}
        if(line.find("terminating auto log")!=line.npos||line.find("[Uploader] Operation finished")!=line.npos||
           line.find("[Uploader] Cancellation received")!=line.npos||line.find("cancelling existing auto log")!=line.npos){
            live=false;current={};continue;
        }
        auto pos=line.find("Report code: ");
        if(live&&pos!=line.npos)current.code=line.substr(pos+13,16);
        if(line.find("an auto log is already in progress")!=line.npos){
            auto key=line.find("\"reportCode\":\"");
            if(key!=line.npos)current.code=line.substr(key+14,16);
        }
    }
    return Link::good(current.code)?current:Link{};
}
struct Attempt {
    i64 start=0,end=0;int id=0,diff=0,result=-1;
    string name,player;Link link;string phase,pct;
    wstring movie;
    bool manual=false,ambiguous=false;
    // Only a newly observed start can accept a live clip. Never persisted.
    bool localStart=false;
    i64 session=0;int pull=0;
    wstring original;
    // A later OBS output can replace the bytes behind a saved path.
    // Keep the history strings intact, including any independent copy.
    enum { ReusedMovie=1, ReusedOriginal=2, ReusedBoth=ReusedMovie|ReusedOriginal };
    int reused=0;
    wstring playback(int shared=0)const{
        int blocked=reused|shared;
        if(!(blocked&ReusedMovie)&&playable(movie))return movie;
        return !(blocked&ReusedOriginal)&&playable(original)?original:wstring{};
    }
    string title()const{return (diff==8?"M+"+to_string(-id):string(tierName(diff)))+" "+name;}
    wstring stamp(bool day=false)const{
        time_t t=start/1000;tm x{};localtime_s(&x,&t);wchar_t b[48]{};
        wcsftime(b,48,day?L"%d %b %Y   %H:%M":L"%H:%M:%S",&x);return b;
    }
    string group()const{return player+"|"+to_string(id)+"|"+to_string(diff)+"|"+to_string(session)+"|"+name;}
};
inline std::optional<Attempt> archonAttempt(const fs::path& folder){
    string raw=readSmall(folder/L"metadata.json");if(raw.empty())return {};
    DataRef root{api.json(raw.c_str())};
    auto f=sub(root,"fight"),type=sub(f,"contentType"),tier=sub(f,"difficulty"),boss=sub(f,"encounter"),lev=sub(f,"level");
    Attempt a;
    if(type.get("id")=="raids"){
        switch(num(tier,"id")){case 1:a.diff=17;break;case 3:a.diff=14;break;case 4:a.diff=15;break;case 5:a.diff=16;break;default:return {};}
        a.id=int(num(boss,"id"));if(a.id<=0)return {};
    }else if(type.get("id")=="mythic-plus"){
        a.diff=8;a.id=-int(num(lev,"id"));if(a.id>=-1)return {};
    }else return {};
    a.name=flat(boss.get("name"));a.start=num(f,"startTime");a.end=num(f,"endTime");
    if(a.start<1000000000000LL||a.start>4000000000000LL||a.end<a.start||a.name.empty())return {};
    a.result=flag(f,"isKill");
    Arr videos{ob.obs_data_get_array(root.ptr,"videos")},players{ob.obs_data_get_array(f.ptr,"players")};
    for(size_t i=0;i<videos.size();i++){
        auto v=videos.at(i);auto id=num(v,"actorId");auto k=wide(v.get("key"));
        if(id<=0||v.get("source")!="disk"||k.empty()||k.find_first_of(L"\\/:")!=wstring::npos)continue;
        for(size_t j=0;j<players.size();j++){
            auto p=players.at(j);if(num(p,"actorId")!=id)continue;
            if(!p.get("name").empty()&&!p.get("serverName").empty())a.player=flat(p.get("name")+"-"+p.get("serverName"));
            break;
        }
        auto file=(folder/k).wstring();if(playable(file))a.movie=file;
        if(!a.player.empty())break;
    }
    if(a.player.empty())return {};
    auto sf=sub(f,"serverFight");Link link{sf.get("reportCode"),int(num(sf,"fightId"))};
    if(link.valid()){
        a.link=link;a.phase=flat(sf.get("phaseLabel"));
        auto desc=sf.get("description");
        if(desc.size()<12 && desc.ends_with("%") && desc.find_first_not_of("0123456789.%")==desc.npos)a.pct=desc;
        if(a.pct.empty() && a.result==0 && num(sf,"fightPercentage")>0 && num(sf,"fightPercentage")<=10000){
            char buf[16];snprintf(buf,16,"%.1f%%",double(num(sf,"fightPercentage"))/100);a.pct=buf;
        }
    }
    return a;
}
// Compare Windows path spellings without probing historical files.
// Only the selected playback candidate needs a filesystem check.
struct RecordingPath {
    wstring value;
    static wstring normalize(wstring s){
        std::replace(s.begin(),s.end(),L'\\',L'/');
        if(s.starts_with(L"//?/")&&s.size()>5&&s[5]==L':')s.erase(0,4);
        if(s.find(L"//")!=s.npos||s.find(L"/.")!=s.npos)
            return fs::path(s).lexically_normal().generic_wstring();
        return s;
    }
    explicit RecordingPath(const wstring& path):value(normalize(path)){}
    bool matches(const wstring& path)const{
        if(value.empty()||path.empty())return false;
        auto other=normalize(path);
        return CompareStringOrdinal(value.c_str(),-1,other.c_str(),-1,TRUE)==CSTR_EQUAL;
    }
    int claims(const Attempt& row)const{
        bool movie=matches(row.movie);
        bool original=row.original==row.movie?movie:matches(row.original);
        return (movie?Attempt::ReusedMovie:0)|(original?Attempt::ReusedOriginal:0);
    }
};
struct Ledger {
    std::vector<Attempt> rows;
    // Rebuild with the ledger, never from a paint or clock callback.
    std::map<std::pair<int,int>,int> raidSaves;
    std::map<string,int> dungeonSaves;
    using Identity=std::tuple<i64,int,int>; // start, encounter ID (negative key level), difficulty
    std::map<Identity,int> pulls;
    int savedFor(const Event& e)const{
        if(e.key()){
            auto i=dungeonSaves.find(flat(e.name));
            return i==dungeonSaves.end()?0:i->second;
        }
        auto i=raidSaves.find({e.id,e.difficulty});
        return i==raidSaves.end()?0:i->second;
    }
    int pullFor(const Event& e)const{
        auto i=pulls.find({e.stamp,e.id,e.difficulty});return i==pulls.end()?1:i->second;
    }
    void order(){
        raidSaves.clear();dungeonSaves.clear();pulls.clear();
        std::map<std::pair<int,int>,std::pair<i64,int>> recent;
        std::sort(rows.begin(),rows.end(),[](auto &a,auto &b){return a.start<b.start;});
        std::map<string,std::pair<i64,i64>> sessions;std::map<string,int> count;
        for(auto &r:rows){
            auto& [last,session]=sessions[r.player];
            if(!last || r.start-last>90*60000LL)session=r.start;
            last=std::max(r.start,r.end);r.session=session;r.pull=++count[r.group()];
            bool saved=(!r.movie.empty()&&!(r.reused&Attempt::ReusedMovie))||
                       (!r.original.empty()&&!(r.reused&Attempt::ReusedOriginal));
            if(r.diff==8){if(saved)++dungeonSaves[r.name];continue;}
            auto key=std::make_pair(r.id,r.diff);
            if(saved)++raidSaves[key];
            // While the roster is being parsed use the previous attempt in this session.
            auto &previous=recent[key];
            int number=r.pull;
            if(r.player.empty()&&!r.end&&previous.first&&r.start-previous.first<=90*60000LL)
                number=previous.second+1;
            pulls[{r.start,r.id,r.diff}]=number;
            previous={std::max(r.start,r.end),number};
        }
    }
    Attempt* lookup(i64 t,int id=0,int diff=0){
        for(auto &r:rows)if(r.start==t&&(!id||id==r.id)&&(!diff||r.diff==diff))return &r;
        return nullptr;
    }
    // UI and recorder callbacks may run after rows have been reordered.
    // Never fall back to wildcard lookup or choose between exact ties.
    Attempt* exact(i64 stamp,int id,int diff){
        Attempt* match=nullptr;
        for(auto& r:rows)if(r.start==stamp&&r.id==id&&r.diff==diff){
            if(match)return nullptr;
            match=&r;
        }
        return match;
    }
    // Older histories can already contain duplicate paths. Check only
    // the selected row, outside startup, paint and timer callbacks.
    struct Clip {wstring file;bool conflict;};
    Clip reviewClip(const Attempt& a)const{
        auto shared=[&](const wstring& file){
            if(file.empty())return false;
            RecordingPath path(file);
            for(const auto& row:rows)if(&row!=&a&&path.claims(row))return true;
            return false;
        };
        bool movie=shared(a.movie);
        bool original=a.original==a.movie?movie:shared(a.original);
        int blocked=(movie?Attempt::ReusedMovie:0)|(original?Attempt::ReusedOriginal:0);
        return {a.playback(blocked),bool(a.reused||blocked)};
    }
    bool attach(Attempt& r,const Link& l,bool manual=false){
        if(!l.valid())return false;
        for(auto& other:rows)if(&other!=&r && other.link==l)return false;
        if(r.manual&&!manual)return false;
        if(!manual&&(r.ambiguous||(r.link.valid()&&r.link!=l))){
            r.ambiguous=true;r.link={};r.phase.clear();r.pct.clear();return false;
        }
        if(manual&&r.link!=l){r.phase.clear();r.pct.clear();}
        r.link=l;r.ambiguous=false;r.manual=manual;return true;
    }
    void merge(const Attempt& a){
        Attempt* r=lookup(a.start,a.id,a.diff);
        if(r&&!r->player.empty()&&!a.player.empty()&&r->player!=a.player){
            if(!r->manual){r->ambiguous=true;r->link={};r->phase.clear();r->pct.clear();}return;
        }
        if(!r){rows.push_back(a);r=&rows.back();r->link={};}
        if(!a.player.empty())r->player=a.player;
        if(a.end){r->end=a.end;r->result=a.result;}
        if(!a.original.empty())r->original=a.original;
        if(!a.movie.empty()){
            if(r->original.empty()&&r->movie!=a.movie&&fs::path(r->movie).extension()==L".mkv")r->original=r->movie;
            r->movie=a.movie;
        }
        if(attach(*r,a.link)){r->phase=a.phase;r->pct=a.pct;}
    }
    bool write(const fs::path &p)const{
        return atomicWrite(p,[&](auto &out){
            for(auto &a:rows){
                out<<a.start<<' '<<a.end<<' '<<a.id<<' '<<a.diff<<' '<<a.result<<' '<<a.manual<<' '<<a.ambiguous<<' '
                   <<std::quoted(flat(a.name))<<' '<<std::quoted(flat(a.player))<<' '<<std::quoted(a.link.code)<<' '<<a.link.fight<<' '
                   <<std::quoted(flat(a.phase))<<' '<<std::quoted(a.pct)<<' '<<std::quoted(utf8(a.movie))<<' '<<std::quoted(utf8(a.original));
                if(a.reused)out<<" reused="<<a.reused;
                out<<'\n';
            }
        });
    }
    void read(const fs::path& path){
        // The dock loads this file before its first paint. Saved rows are
        // chronological, so a new maximum needs no search or index entry.
        i64 newest=0;
        for(const auto& row:rows)newest=std::max(newest,row.start);
        std::set<Identity> seen;
        size_t indexed=0;
        auto duplicate=[&](const Attempt& a){
            if(a.start>newest){newest=a.start;return false;}
            // Preserve lookup's wildcard semantics for zero fields.
            if(!a.id||!a.diff)return lookup(a.start,a.id,a.diff)!=nullptr;
            // Only index accepted rows, including any from a previous read.
            while(indexed<rows.size()){
                const auto& row=rows[indexed++];
                seen.emplace(row.start,row.id,row.diff);
            }
            return seen.contains({a.start,a.id,a.diff});
        };
        std::ifstream f(path,std::ios::binary);string line;
        while(getline(f,line)){
            std::istringstream in(line);Attempt a;string mov;
            if(!(in>>a.start>>a.end>>a.id>>a.diff>>a.result>>a.manual>>a.ambiguous
                >>std::quoted(a.name)>>std::quoted(a.player)>>std::quoted(a.link.code)>>a.link.fight
                >>std::quoted(a.phase)>>std::quoted(a.pct)>>std::quoted(mov)))continue;
            if(a.start<1000000000000LL||a.start>4000000000000LL||duplicate(a))continue;
            if(!a.link.valid())a.link={};
            a.movie=wide(mov);
            string source;
            if(in>>std::quoted(source)){
                a.original=wide(source);
                // Older rows end at the original. An invalid reuse mask
                // cannot safely identify which of the two paths to trust.
                string marker;
                if(in>>marker&&marker.starts_with("reused=")){
                    int bits=number(marker.substr(7));
                    a.reused=bits>0&&bits<=Attempt::ReusedBoth?bits:Attempt::ReusedBoth;
                }
            }else if(fs::path(a.movie).extension()==L".mkv")a.original=a.movie;
            rows.emplace_back(std::move(a));
        }
        order();
    }
};
inline int eventId(const Event& e){return e.key()?-e.level:e.id;}
inline int eventDiff(const Event& e){return e.key()?8:e.difficulty;}
inline string getPov(const Event& e){
    if(e.logPath.empty())return {};
    try{auto r=readRoster(e);for(auto &p:r.rows)if(p.guid==r.pov&&!p.name.empty())return flat(p.name);}catch(...){}
    return {};
}
// The background thread reads immutable snapshots of recordings. The UI owns the ledger.
struct History:Ledger {
    std::atomic_bool quit{false};std::thread thread;
    std::mutex lock;std::condition_variable cv;
    std::deque<Event> pov;std::vector<Attempt> pending;
    std::map<wstring,fs::file_time_type> seen;
    bool scan=false,urgent=false,dirty=false,error=false;wstring dir;
    Link currentReport;
    i64 nextReport=0;bool readReport=false;
    Link report(i64 wall){
        {std::lock_guard g(lock);if(Link::good(currentReport.code))return currentReport;}
        if(rows.empty())return {};
        auto& r=rows.back();
        if(wall-std::max(r.start,r.end)>90*60000LL||r.ambiguous)return {};
        // An unlinked pull could be the first in a new report.
        return r.link.valid()?r.link:Link{};
    }
    void rescan(){std::lock_guard g(lock);urgent=true;nextScan=nextReport=0;}
    std::optional<Ledger> snapshot;fs::path file;
    i64 nextScan=0,active=0,saveAt=0;
    int activeMap=0,activeKeyId=0,activeId=0,activeDiff=0;
    bool isActive(const Attempt& a)const{
        return active && a.start==active && a.id==activeId && a.diff==activeDiff;
    }
    Attempt* currentRow(){return active?exact(active,activeId,activeDiff):nullptr;}
    KeyExit provisional;
    StartOrder starts;
    ~History(){shutdown();}
    void init(const wstring &ini){
        if(ini.empty()||!ob.ready)return;
        file=fs::path(ini).parent_path()/L"attempts-v1.txt";read(file);
        thread=std::thread([this]{run();});
    }
    void shutdown(){
        if(!thread.joinable())return;
        {std::lock_guard g(lock);quit=true;}
        cv.notify_one();thread.join();
        if(dirty || snapshot || error)write(file);
    }
    void touch(){dirty=true;order();}
    void track(const Event& e,i64 wall){
        if(e.kind==Kind::Death)return;
        if(auto start=provisional.confirmation(e,wall)){
            if(auto a=exact(start,-e.level,8)){
                a->end=e.stamp;a->result=1;touch();nextScan=0;
            }
            return;
        }
        if(e.kind==Kind::Reset||e.kind==Kind::Zone){
            if(e.kind==Kind::Reset)active=0;
            else if(auto a=currentRow();a&&e.stamp>=active){
                if(a->diff==8&&keyDeparture(activeMap,active,e)){
                    provisional={active,e.stamp,activeMap,activeKeyId,-a->id};
                    a->end=e.stamp;a->result=0;active=0;touch();nextScan=0;
                }else if((activeMap>0&&e.map!=activeMap)||
                          (e.difficulty!=a->diff&&!(a->diff==8&&e.difficulty==23)))active=0;
            }
            return;
        }
        if(e.kind==Kind::Raid||e.key()){
            if(e.stamp<=active || !starts.take(e,wall))return;
            // Replayed starts after restart cannot prove that an existing
            // row belongs to this recording, even if it has no clip yet.
            activeId=eventId(e);activeDiff=eventDiff(e);
            if(auto prior=lookup(e.stamp,activeId,activeDiff)){
                prior->localStart=false;active=0;return;
            }
            active=e.stamp;activeMap=e.map;activeKeyId=e.key()?e.id:0;nextReport=0;
            rows.push_back({active,0,activeId,activeDiff,-1,flat(e.name)});
            rows.back().localStart=true;touch();
            return;
        }
        auto r=currentRow();if(!r||e.stamp<active)return;
        if((e.kind==Kind::RaidEnd&&e.id==r->id&&e.difficulty==r->diff)||
            (r->diff==8&&matchesKeyEnd(e,activeMap,activeKeyId,-r->id))){
            r->end=e.stamp;r->result=e.result;active=0;touch();nextScan=0;
        }
    }
    void identify(const Event& e){
        if(!thread.joinable()||e.logPath.empty())return;
        std::lock_guard g(lock);pov.push_back(e);cv.notify_one();
    }
    bool onFile(const Event& start,const wstring& path){
        if((start.kind!=Kind::Raid&&!start.key())||path.empty()||start.name.empty())return false;
        auto a=exact(start.stamp,eventId(start),eventDiff(start));
        // Keys store the level in the ID field. Check the dungeon name too.
        bool fresh=a&&a->localStart&&!a->ambiguous&&a->name==flat(start.name);
        RecordingPath output(path);
        bool collision=false,changed=false;
        for(auto& other:rows){
            if(fresh && &other==a)continue;
            int bits=output.claims(other);
            if(!bits)continue;
            collision=true;
            if(bits&~other.reused){other.reused|=bits;changed=true;}
        }
        // Rejecting the new link alone would still let an older pull play
        // the new bytes. Persist the warning even for a replay after restart.
        if(changed)touch();
        if(collision||!fresh)return false;
        if(!a->original.empty()||!a->movie.empty())
            return !(a->reused&Attempt::ReusedOriginal)&&output.matches(a->original);
        a->original=a->movie=path;touch();nextScan=0;
        return true;
    }
    bool pulse(const wstring& root,i64 now,bool visible){
        if(!thread.joinable())return false;
        std::vector<Attempt> batch;bool failed=false;
        {std::lock_guard g(lock);pending.swap(batch);failed=error;
         if(now>=nextReport&&!root.empty()){readReport=true;nextReport=now+(active?5000:20000);cv.notify_one();}
         if(now>=nextScan&&!root.empty()){
             nextScan=now+(visible?15000:45000);if(dir!=root)urgent=true;dir=root;scan=true;cv.notify_one();
         }}
        bool changed=!batch.empty();
        for(auto& a:batch)merge(a);
        if(changed)touch();
        if(dirty&&now>=saveAt){
            std::lock_guard g(lock);snapshot=Ledger{rows};dirty=false;saveAt=now+500;cv.notify_one();
        }
        if(failed&&!dirty&&now>=saveAt+5000)dirty=true;
        return changed;
    }
    void importFolder(const wstring& root,bool deep=true){
        if(!local(root)||GetDriveTypeW(root.substr(0,3).c_str())==DRIVE_REMOTE)return;
        std::vector<fs::path> paths;
        for(auto& ent:fs::directory_iterator(root,fs::directory_options::skip_permission_denied)){
            if(quit)return;
            auto p=ent.path();auto name=p.filename().wstring();
            if(name.size()<19||name[4]!='-'||name[7]!='-'||!ent.is_directory())continue;
            if(!deep){
                // Rescan only recent folders between full imports.
                std::time_t cutoff=time(nullptr)-48*3600;std::tm stamp{};localtime_s(&stamp,&cutoff);
                wchar_t threshold[24];std::wcsftime(threshold,24,L"%Y-%m-%d",&stamp);
                if(name<threshold)continue;
            }
            if(GetFileAttributesW(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)continue;
            paths.push_back(p);
        }
        std::sort(paths.rbegin(),paths.rend());
        std::vector<Attempt> set;
        for(auto& p:paths){
            if(quit)break;
            try{
                auto f=p/L"metadata.json";std::error_code ec;
                auto t=fs::last_write_time(f,ec);if(ec)continue;
                auto key=f.wstring();auto prev=seen.find(key);if(prev!=seen.end()&&prev->second==t)continue;
                if(auto a=archonAttempt(p)){set.push_back(std::move(*a));seen[key]=t;}
            }catch(...){}
        }
        std::lock_guard g(lock);pending.insert(pending.end(),std::make_move_iterator(set.begin()),std::make_move_iterator(set.end()));
    }
    void run(){
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        while(!quit){
            std::unique_lock g(lock);cv.wait(g,[&]{return quit||scan||readReport||snapshot||!pov.empty();});
            if(quit)break;
            if(snapshot){
                auto copy=std::move(*snapshot);snapshot.reset();g.unlock();
                auto ok=copy.write(file);g.lock();error=!ok;continue;
            }
            if(!pov.empty()){
                auto e=std::move(pov.front());pov.pop_front();g.unlock();
                auto player=getPov(e);if(player.empty())continue;
                g.lock();pending.push_back({e.stamp,0,eventId(e),eventDiff(e),-1,e.name,player});continue;
            }
            if(readReport){
                readReport=false;g.unlock();Link found;
                try{found=liveReport(logFolder());}catch(...){}
                g.lock();currentReport=found;continue;
            }
            auto root=dir;bool deep=urgent;urgent=false;scan=false;g.unlock();
            try{importFolder(root,deep);}catch(...){}
        }
    }
};
} // namespace rl
