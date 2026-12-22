// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "history.hpp"
#include "mkv.hpp"

namespace rl {
namespace archive {
inline bool originalMKV(const Attempt& a){
    const auto& p=a.original.empty()?a.movie:a.original;
    return p.size()>4&&!_wcsicmp(p.c_str()+p.size()-4,L".mkv");
}
inline bool validLocal(const wstring& p){
    return local(p)&&GetDriveTypeW(p.substr(0,3).c_str())!=DRIVE_REMOTE;
}
inline i64 rowTime(const string& s){
    auto n=s.find("  ");if(n==string::npos||n>36)return 0;
    auto t=string_view(s).substr(0,n);
    if(t.starts_with("\xef\xbb\xbf"))t.remove_prefix(3);
    return timestamp(t);
}
struct Log {
    fs::path path;
    i64 first=0,last=0,length=0;
};
inline string stripCR(string s){
    if(!s.empty()&&s.back()=='\r')s.pop_back();
    return s;
}
inline Log bounds(const fs::path& p){
    Log log{p};
    std::ifstream in(p,std::ios::binary|std::ios::ate);
    if(!in||(log.length=in.tellg())<=0)return {};
    string line;in.seekg(0);
    for(int i=0;i<16&&getline(in,line);++i)if((log.first=rowTime(line)))break;
    in.clear();in.seekg(std::max<i64>(0,log.length-16384));
    while(in&&in.tellg()<log.length&&getline(in,line))if(auto t=rowTime(line))log.last=std::max(log.last,t);
    return log;
}
// Search by combat timestamp, then verify the event itself. Reading a narrow
// window on each side of the seek accounts for events flushed in batches.
inline std::optional<Event> findEvent(const Log& log,const Attempt& a,bool end,const Event* start=nullptr){
    const i64 target=end?a.end:a.start;
    if(target+2000<log.first||target-2000>log.last)return {};
    std::ifstream in(log.path,std::ios::binary);
    if(!in)return {};
    i64 lo=0,hi=log.length;
    string line;
    while(hi-lo>65536){
        auto mid=(lo+hi)/2;in.clear();in.seekg(mid);getline(in,line);
        if(!getline(in,line)){hi=mid;continue;}
        i64 t=rowTime(line);
        if(!t||t>=target)hi=mid;else lo=mid;
    }
    lo=std::max<i64>(0,lo-256*1024);hi=std::min(log.length,hi+256*1024);
    in.clear();in.seekg(lo);if(lo)getline(in,line);
    i64 here=in.tellg();
    while(here>=0&&here<hi&&getline(in,line)){
        i64 offset=here;here+=i64(line.size())+1;
        auto head=string_view(line).substr(0,64);
        if(head.find("ENCOUNTER_")==head.npos&&head.find("CHALLENGE_MODE_")==head.npos&&
           (!end||head.find("ZONE_CHANGE,")==head.npos))continue;
        auto e=parse(stripCR(line));
        if(!e||e->stamp!=target)continue;
        if(!end){
            if(!(e->kind==Kind::Raid||e->key())||eventId(*e)!=a.id||eventDiff(*e)!=a.diff||flat(e->name)!=a.name)continue;
        }else if(start&&start->key()){
            if(e->kind==Kind::Zone&&a.result==0&&keyDeparture(start->map,start->stamp,*e))return e;
            if(!matchesKeyEnd(*e,start->map,start->id,start->level)||e->result!=a.result)continue;
        }else if(e->kind!=Kind::RaidEnd||e->id!=a.id||e->difficulty!=a.diff||e->result!=a.result)continue;
        e->logPath=log.path.wstring();e->logOffset=offset;
        return e;
    }
    return {};
}
struct Item {
    Attempt attempt;
    Job job;
    uint64_t bytes=0,modified=0;
    wstring stem,reason;
    enum State {Review,Ready,Exists,Saved,Failed} state=Review;
};
inline void verifyStage(const fs::path& p,const Job& job){
    auto a=archonAttempt(p);
    require(a&&a->start==job.pull.stamp&&a->end==job.pull.endTime&&a->result==job.pull.result&&
            a->id==eventId(job.pull)&&a->diff==eventDiff(job.pull)&&!a->movie.empty()&&
            isMovie(a->movie)&&fs::file_size(a->movie)>1024,"Replay verification failed");
}
inline void prepare(Item& item,const std::vector<Log>& logs,const wstring& dst){
    auto& a=item.attempt;
    require(a.start>0&&a.end>a.start&&(a.result==1||a.result==0),"Missing confirmed end");
    const auto& file=a.original.empty()?a.movie:a.original;
    require(originalMKV(a)&&validLocal(file)&&playable(file),"Original MKV unavailable");
    auto media=mkv::inspect(file);
    require(std::abs(media.created-a.start)<=30000,"Recording time mismatch");
    require(media.created+media.duration+3000>=a.end,"Recording ends early");
    std::optional<Event> pull;
    bool found=false;
    for(auto& log:logs){
        auto e=findEvent(log,a,false);if(!e)continue;
        found=true;auto end=findEvent(log,a,true,&*e);
        if(!end)continue;
        require(!pull,"Multiple matching combat logs");
        pull=e;pull->result=a.result;pull->endTime=a.end;pull->exitedKey=end->kind==Kind::Zone;
    }
    require(bool(pull),found?"Check end in combat log":"Combat log start missing");
    auto roster=readRoster(*pull);
    require(roster.ready(pull->size),"Check roster and POV");
    if(!a.player.empty()){
        auto me=std::find_if(roster.rows.begin(),roster.rows.end(),[&](auto& p){return p.guid==roster.pov;});
        require(me!=roster.rows.end()&&flat(me->name)==a.player,"Player mismatch");
    }
    auto info=describe(*pull,media.video,media.created,roster);
    item.job={true,dst,file,*pull,media.video,media.created};
    item.stem=info.stem;item.bytes=media.bytes;item.modified=media.modified;
    item.state=fs::exists(fs::path(dst)/info.stem)?Item::Exists:Item::Ready;
}
inline void unchanged(const Item& x){
    auto media=mkv::inspect(x.job.source);
    require(media.bytes==x.bytes&&media.modified==x.modified&&media.created==x.job.started,"Original changed. Rescan");
    auto log=bounds(x.job.pull.logPath);
    auto pull=findEvent(log,x.attempt,false);
    require(pull&&pull->logOffset==x.job.pull.logOffset&&findEvent(log,x.attempt,true,&*pull),"Log changed. Rescan");
    pull->result=x.attempt.result;pull->endTime=x.attempt.end;
    auto roster=readRoster(*pull);require(roster.ready(pull->size),"Roster incomplete");
    auto info=describe(*pull,media.video,media.created,roster);
    require(info.stem==x.stem,"Roster changed. Rescan");
}

struct Snapshot {
    std::vector<Item> items;
    wstring path,notice;
    size_t done=0,total=0;
    bool scanning=false;
};
struct Converter {
    std::thread thread;
    std::atomic_bool active{false},cancel{false},hold{false},changed{false};
    std::atomic_int percent{0};
    std::mutex lock;
    Snapshot state;
    std::vector<Attempt> completed;
    ~Converter(){shutdown();}
    void shutdown(){cancel=true;if(thread.joinable())thread.join();}
    void stop(){cancel=true;}
    bool checkpoint()const{
        while(hold&&!cancel)Sleep(80);
        return !cancel;
    }
    static bool remuxProgress(void* ptr,float progress){
        auto& self=*static_cast<Converter*>(ptr);
        if(std::isfinite(progress))self.percent=int(std::clamp(progress,0.f,100.f));
        return self.checkpoint();
    }
    Snapshot snapshot(){
        std::lock_guard guard(lock);return state;
    }
    bool poll(History& history){
        if(!changed.exchange(false))return false;
        std::vector<Attempt> saved;
        {std::lock_guard guard(lock);saved.swap(completed);}
        if(!saved.empty()){
            for(auto& a:saved)history.merge(a);
            history.touch();history.rescan();
        }
        return true;
    }
    void update(const Snapshot& s){
        std::lock_guard guard(lock);state=s;changed=true;
    }
    template<class F> bool launchTask(Snapshot start,F fn){
        if(active)return false;
        if(thread.joinable())thread.join();
        cancel=false;percent=0;active=true;update(start);
        try{
            thread=std::thread([this,s=std::move(start),fn=std::move(fn)]()mutable{
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                try{fn(s);}
                catch(const fs::filesystem_error&){s.notice=L"Folder inaccessible. Check paths.";}
                catch(const std::exception& ex){s.notice=wide(ex.what());}
                catch(...){s.notice=L"Conversion stopped. Originals kept.";}
                if(cancel)s.notice=L"Cancelled. Finished replays kept.";
                s.scanning=false;
                {std::lock_guard guard(lock);state=std::move(s);active=false;changed=true;}
            });
        }catch(...){active=false;return false;}
        return true;
    }
    using Times=std::set<i64>;
    Times existing(const wstring& root){
        Times times;
        if(!fs::exists(root))return times;
        for(const auto& entry:fs::directory_iterator(root)){
            if(!checkpoint())break;
            if(!entry.is_directory())continue;
            auto raw=readSmall(entry.path()/L"metadata.json");
            if(raw.empty())continue;
            DataRef obj{api.json(raw.c_str())};auto fight=sub(obj,"fight");
            i64 t=num(fight,"startTime");if(t>0)times.insert(t);
        }
        return times;
    }
    static bool present(const Times& times,i64 stamp){
        auto it=times.lower_bound(stamp-3000);
        return it!=times.end()&&*it<=stamp+3000;
    }
    bool scan(const std::vector<Attempt>& rows,const Settings& prefs,i64 only=0){
        Snapshot initial;initial.scanning=true;initial.notice=L"Checking recordings...";
        std::vector<Attempt> candidates;
        for(auto i=rows.rbegin();i!=rows.rend();++i)
            if((!only||only==i->start)&&originalMKV(*i))candidates.push_back(*i);
        initial.total=candidates.size();
        return launchTask(std::move(initial),[this,rows=std::move(candidates),prefs](Snapshot& s){
            if(rows.empty()){s.notice=L"No tracked MKV originals.";return;}
            auto root=prefs.automatic?discover(logFolder()):prefs.archonDir;
            require(validLocal(root)&&fs::path(root).filename()==L"warcraft-live"&&
                    fs::is_directory(fs::path(root).parent_path())&&
                    (!fs::exists(root)||fs::is_directory(root)),"Choose an Archon folder first");
            s.path=root;
            require(validLocal(prefs.folder)&&fs::is_directory(prefs.folder),"Check the combat log folder");
            auto times=existing(root);
            std::vector<Log> logs;
            for(const auto& f:fs::directory_iterator(prefs.folder)){
                if(!checkpoint())return;
                auto name=f.path().filename().wstring();
                if(!name.starts_with(L"WoWCombatLog-")||!name.ends_with(L".txt")||!f.is_regular_file())continue;
                auto l=bounds(f.path());
                if(l.first&&l.last>=l.first)logs.push_back(std::move(l));
            }
            for(auto& a:rows){
                if(!checkpoint())return;
                Item x{a};
                try{
                    if(present(times,a.start))x.state=Item::Exists;
                    else prepare(x,logs,root);
                }catch(const fs::filesystem_error&){x.reason=L"File or folder unavailable";}
                catch(const std::exception& ex){x.reason=wide(ex.what());}
                s.items.push_back(std::move(x));++s.done;
                if(s.done%4==0)update(s);
            }
            s.notice=L"Choose recordings to convert.";
        });
    }
    bool convert(const Times& selected){
        if(active||selected.empty())return false;
        auto initial=snapshot();initial.done=initial.total=0;
        for(auto& x:initial.items)if(selected.count(x.attempt.start)&&x.state==Item::Ready)++initial.total;
        if(!initial.total)return false;
        initial.notice=L"Checking for existing replays...";
        return launchTask(std::move(initial),[this,selected](Snapshot& s){
            auto times=existing(s.path);
            uint64_t need=32*1024*1024;
            for(auto& x:s.items)if(selected.count(x.attempt.start)&&x.state==Item::Ready&&!present(times,x.attempt.start))
                need+=x.bytes+x.bytes/50;
            require(fs::space(fs::path(s.path).parent_path()).available>=need,"Not enough free space");
            size_t saved=0,failed=0;
            for(auto& x:s.items){
                auto stamp=x.attempt.start;
                if(x.state!=Item::Ready||!selected.count(stamp))continue;
                if(!checkpoint())return;
                percent=0;s.notice=wide(x.attempt.title());update(s);
                try{
                    auto folder=fs::path(s.path)/x.stem;
                    if(present(times,stamp)||fs::exists(folder))x.state=Item::Exists;
                    else{
                        unchanged(x);if(!checkpoint())return;
                        publish(x.job,cancel,remuxProgress,this,verifyStage);
                        auto result=x.attempt;
                        result.original=x.job.source;
                        result.movie=(folder/(x.stem+L".mp4")).wstring();
                        {std::lock_guard guard(lock);completed.push_back(std::move(result));}
                        x.state=Item::Saved;times.insert(stamp);++saved;
                    }
                }catch(const std::exception& ex){
                    if(cancel)return;
                    x.state=Item::Failed;++failed;
                    x.reason=dynamic_cast<const fs::filesystem_error*>(&ex)?L"Disk error. Original kept":wide(ex.what());
                }
                ++s.done;update(s);
            }
            s.notice=std::to_wstring(saved)+L" saved";
            if(failed)s.notice+=L", "+std::to_wstring(failed)+L" failed";
            s.notice+=L". Refresh Archon.";
        });
    }
};
} // namespace archive
} // namespace rl
