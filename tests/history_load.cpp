// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/history.hpp"
#include <cassert>
#include <chrono>
#include <stdexcept>
using namespace rl;

static void checkRecordingIdentity(){
    constexpr i64 t=1800000000000LL;
    for(int diff:{17,14,15,16,8}){
        Event start=diff==8?Event{Kind::Key,t,587,0,20,2813,"Dungeon"}:
                            Event{Kind::Raid,t,42,diff,0,3004,"Test Boss"};
        History db;
        int id=eventId(start);
        Attempt other{t,t+1000,diff==8?-19:43,diff,0,"Earlier"};
        other.movie=L"old.mp4";other.original=L"old.mkv";
        db.rows.push_back(other);
        if(diff!=8){
            db.rows.push_back({t,0,42,diff==16?15:16,-1,start.name});
            db.rows.push_back({t-60000,t-45000,42,diff,0,start.name});
        }
        db.track(start,t);
        assert(db.isActive(*db.exact(t,id,diff))&&!db.isActive(*db.exact(t,other.id,diff)));
        if(diff!=8){
            auto alternate=start;alternate.difficulty=diff==16?15:16;
            assert(db.pullFor(start)==2&&db.pullFor(alternate)==1);
        }
        auto wrong=start;wrong.name="Different";
        assert(!db.onFile(wrong,L"wrong.mkv"));
        assert(!db.onFile(start,L""));
        if(start.key()){
            db.track({Kind::Zone,t+67000,0,0,0,2694},t+67000);
            assert(db.exact(t,id,diff)->result==0);
        }
        auto end=start;end.kind=start.key()?Kind::KeyEnd:Kind::RaidEnd;
        end.stamp+=68000;end.result=1;db.track(end,end.stamp);
        assert(!db.active&&db.exact(t,id,diff)->result==1);

        // The stop can arrive after the next start and a ledger re-sort.
        db.track({Kind::Raid,t+70000,44,16,0,3004,"Next"},t+70000);
        assert(db.onFile(start,L"new.mkv")&&db.onFile(start,L"new.mkv"));
        assert(!db.onFile(start,L"replacement.mkv"));
        auto old=db.exact(t,other.id,diff);
        assert(old->movie==L"old.mp4"&&old->original==L"old.mkv"&&old->result==0);
        auto saved=db.exact(t,id,diff);
        assert(saved->movie==L"new.mkv"&&saved->original==L"new.mkv");
        assert(db.currentRow()->movie.empty());

        History conflict;
        conflict.track(start,t);
        auto copy=conflict.rows.front();
        conflict.rows.push_back(copy);
        assert(!conflict.exact(t,id,diff)&&!conflict.onFile(start,L"ambiguous.mkv"));
        assert(conflict.rows[0].movie.empty()&&conflict.rows[1].movie.empty());
    }
    puts("PASS: same-time raids and keys, delayed videos, duplicate and conflicting callbacks.");
}

static void checkReusedPaths(const fs::path& folder){
    constexpr i64 t=1800000000000LL;
    Event raid{Kind::Raid,t,42,16,0,3004,"Test Boss"};
    Event key{Kind::Key,t+60000,587,0,20,2813,"Dungeon"};
    auto file=folder/"reused.txt";
    auto clip=folder/"clip.mkv",copy=folder/"copy.mp4";
    std::ofstream(clip)<<"one";std::ofstream(copy)<<"two";
    auto path=clip.wstring(),alternate=copy.wstring();
    auto alias=folder.generic_wstring()+L"/sub/../CLIP.MKV";

    for(int fields:{Attempt::ReusedMovie,Attempt::ReusedOriginal,Attempt::ReusedBoth}){
        History db;
        db.track(raid,t);
        assert(db.onFile(raid,path)&&db.onFile(raid,alias));
        auto first=db.currentRow();
        if(fields==Attempt::ReusedMovie)first->original=alternate;
        if(fields==Attempt::ReusedOriginal)first->movie=alternate;
        db.track(key,key.stamp);
        db.dirty=false;
        assert(!db.onFile(key,alias)&&db.dirty);
        assert(db.currentRow()->movie.empty()&&db.currentRow()->original.empty());
        assert(!db.onFile(key,path)&&!db.onFile(raid,path));
        assert(!db.savedFor(key)&&db.savedFor(raid)==(fields!=Attempt::ReusedBoth));
        assert(db.write(file));
        History restored;restored.read(file);
        auto old=restored.exact(t,42,16);
        assert(old&&old->reused==fields&&old->movie==(fields==Attempt::ReusedOriginal?alternate:path));
        assert(old->original==(fields==Attempt::ReusedMovie?alternate:path));
        auto choice=restored.reviewClip(*old);
        assert(choice.conflict&&choice.file==(fields==Attempt::ReusedBoth?wstring{}:alternate));
        assert(restored.savedFor(raid)==(fields!=Attempt::ReusedBoth));
        assert(restored.exact(key.stamp,-20,8)->movie.empty());
        assert(fs::remove(file));
    }
    // A saved identity is not a fresh callback even if the path matches.
    {
        History db;db.track(raid,t);assert(db.onFile(raid,path)&&db.write(file));
        History restart;restart.read(file);restart.track(raid,t);
        assert(!restart.onFile(raid,path)&&restart.rows.front().playback().empty());
        assert(fs::remove(file));
    }
    // Older ledgers can contain duplicates before the first live event.
    {
        History db;db.track(raid,t);assert(db.onFile(raid,path));
        db.track(key,key.stamp);
        db.currentRow()->original=folder.generic_wstring()+L"/CLIP.mkv";
        assert(db.write(file));
        Ledger old;old.read(file);
        for(auto& row:old.rows){
            auto choice=old.reviewClip(row);
            assert(choice.conflict&&choice.file.empty());
        }
        assert(fs::remove(file));
    }
    // Same filename in a different folder is independent. A late callback
    // for the older pull cannot claim the newer pull's output.
    {
        History db;db.track(raid,t);db.track(key,key.stamp);
        assert(db.onFile(key,path)&&!db.onFile(raid,alias));
        assert(db.onFile(raid,(folder/"elsewhere"/"clip.mkv").wstring()));
        assert(!db.savedFor(key)&&db.savedFor(raid)==1);
    }
    assert(fs::file_size(clip)==3&&fs::file_size(copy)==3);
    assert(fs::remove(clip)&&fs::remove(copy));
    puts("PASS: reused output paths, independent copies, delayed callbacks and restart.");
}

// Only temporary placeholder files. No OBS runtime or user history needed.
int main(){
    checkRecordingIdentity();
    auto folder=fs::temp_directory_path()/("raidlens-"+uuid());
    if(!fs::create_directory(folder))throw std::runtime_error("Cannot create history test folder");
    checkReusedPaths(folder);
    auto file=folder/"attempts-v1.txt";
    {
        std::ofstream out(file,std::ios::binary);
        out<<R"(1800000000000 0 42 16 -1 0 0 "Truncated"
1800000000000 1800000015000 42 16 0 1 0 "Test Boss" "Test" "abcdefghijklmnop" 7 "" "" "first.mkv" "raw.mkv"
1800000060000 0 -20 8 -1 0 0 "Dungeon" "Test" "" 0 "" "" "key.mkv"
1800000000000 0 42 16 1 0 0 "Conflict" "Test" "" 0 "" "" "wrong.mkv"
1800000000000 0 42 15 -1 0 0 "Heroic" "Test" "" 0 "" "" ""
1800000000000 0 43 16 -1 0 0 "Other" "Test" "" 0 "" "" ""
1800000000000 0 0 16 -1 0 0 "Wildcard" "Test" "" 0 "" "" ""
1800000000000 0 42 0 -1 0 0 "Wildcard" "Test" "" 0 "" "" ""
1799999940000 1799999955000 42 16 0 0 0 "Test Boss" "Test" "" 0 "" "" "earlier.mkv"
1800000120000 0 44 16 -1 0 0 "Later" "Test" "" 0 "" "" ""
1800000120000 0 44 16 1 0 0 "Conflict" "Test" "" 0 "" "" "wrong.mkv"
)";
        assert(out.good());
    }
    Ledger db;
    for(int pass=0;pass<2;++pass){
        db.read(file);
        assert(db.rows.size()==6&&db.rows.front().start==1799999940000LL);
        auto first=db.lookup(1800000000000LL,42,16);
        assert(first&&first->manual&&first->link.fight==7&&first->result==0&&first->pull==2);
        assert(first->movie==L"first.mkv"&&first->original==L"raw.mkv");
        assert(db.lookup(first->start,42,15)&&db.lookup(first->start,43,16));
        assert(db.rows.back().movie.empty()&&db.rows.back().result==-1);
        auto key=db.lookup(1800000060000LL,-20,8);
        assert(key&&key->original==L"key.mkv"&&db.dungeonSaves.at("Dungeon")==1);
        assert(db.raidSaves.at({42,16})==2);
    }
    {
        History restarted;restarted.read(file);
        for(auto start:{Event{Kind::Raid,1800000000000LL,42,16,0,3004,"Test Boss"},
                        Event{Kind::Key,1800000060000LL,587,0,20,2813,"Other Dungeon"},
                        Event{Kind::Raid,1800000120000LL,44,16,0,3004,"Later"}}){
            restarted.track(start,start.stamp);
            assert(!restarted.active&&!restarted.onFile(start,L"replayed.mkv"));
            auto end=start;end.kind=start.key()?Kind::KeyEnd:Kind::RaidEnd;
            end.stamp+=5000;end.result=1;restarted.track(end,end.stamp);
        }
        assert(restarted.rows.size()==6);
        auto first=restarted.exact(1800000000000LL,42,16);
        assert(first->result==0&&first->original==L"raw.mkv"&&first->movie==L"first.mkv");
        assert(restarted.exact(1800000060000LL,-20,8)->original==L"key.mkv");
        assert(restarted.rows.back().movie.empty()&&!restarted.rows.back().end);
    }
    puts("PASS: local history order, duplicate identities, original clips and repeated reads.");
    {
        using Clock=std::chrono::steady_clock;
        for(int count:{421,5000,10000,20000,40000}){
            std::ofstream out(file,std::ios::binary);
            for(int i=0;i<count;++i){
                auto t=1800000000000LL+i*60000LL;
                out<<t<<' '<<t+15000<<" 42 16 "<<(i%421==420)
                   <<" 0 0 \"Test Boss\" \"Test\" \"\" 0 \"\" \"\" \"clip"<<i<<".mkv\" \"clip"<<i<<".mkv\"\n";
            }
            out.close();assert(out.good());
            std::array<double,7> samples{};
            for(auto& ms:samples){
                Ledger loaded;
                auto before=Clock::now();
                loaded.read(file);
                ms=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
                assert(loaded.rows.size()==size_t(count)&&loaded.rows.back().pull==count);
                assert(loaded.raidSaves.at({42,16})==count&&loaded.rows[420].result==1);
            }
            std::sort(samples.begin(),samples.end());
            printf("%d attempts, median of seven local reads: %.2f ms\n",count,samples[3]);
        }
    }
    fs::remove(file);fs::remove(folder);
}
