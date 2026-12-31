// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/history.hpp"
#include <cassert>
#include <chrono>
#include <stdexcept>
using namespace rl;

// No OBS runtime, video files or user history needed.
int main(){
    auto folder=fs::temp_directory_path()/("raidlens-"+uuid());
    if(!fs::create_directory(folder))throw std::runtime_error("Cannot create history test folder");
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
