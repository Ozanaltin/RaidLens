// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/encounter.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
using namespace rl;
const string day="12/13/2026 18:44:47.8273  ";
const string key="CHALLENGE_MODE_START,\"Murder Row\",2813,587,20,[10,9,147]";
const string died="UNIT_DIED,0000000000000000,nil,0x80000000,0x80000000,Player-1,\"Tester-Realm\",0x511,0x80000000,0";
void test(){
    auto t=timestamp(day);assert(t>0);
    assert(clockText(814)==L"13:34" && clockText(3601)==L"60:01");
    assert(limitSeconds(587,2813)==2040 && limitSeconds(584,2859)==1800 &&
           limitSeconds(250,1877)==1920 && limitSeconds(249,1762)==1980 &&
           limitSeconds(399,2521)==1680 && limitSeconds(585,2923)==1800 &&
           limitSeconds(586,2825)==1920 && limitSeconds(588,2993)==1800);
    assert(!limitSeconds(222,777) && !limitSeconds(587,666));
    for(int level:{2,4,5,6,11,12,20,29})
        assert(penaltySeconds(level,false)==(level<6?0:level<12?5:15));
    assert(penaltySeconds(7,true)==15);
    Tracker tr;
    auto send=[&](string row,i64 ms=0,i64 latency=0){
        auto evt=parse(day+row);assert(evt);evt->stamp+=ms;
        tr.event(*evt,ms+latency,t+ms+latency);
    };
    auto &c=tr.live;
    send(key,0,1200);assert(c.pull.guile&&c.active()&&c.key()&&c.limit==2040);
    assert(c.elapsed(7900)==0 && c.elapsed(9000)==1000);
    send("ENCOUNTER_START,123,\"Boss\",8,5,2813",9000);
    send("ENCOUNTER_END,123,\"Boss\",8,5,0,35000",44000);
    send("ZONE_CHANGE,2813,\"Subzone\",8",48000);
    assert(c.active()&&c.key()&&c.elapsed(822000)==814000);
    send(died,823000);send(died,823000);
    assert(c.deaths==1&&c.penalty==15&&c.elapsed(823000)==830000);
    send(died,850000);assert(c.deaths==2&&c.penalty==30);
    assert(!parse(day+died.substr(0,died.size()-1)+"1"));
    for(auto token:{"Creature-","Pet-"}){
        auto x=died;x.replace(x.find("Player-"),7,token);assert(!parse(day+x));
    }
    auto outside=died;outside.replace(outside.find("0x511"),5,"0x518");assert(!parse(day+outside));
    send("CHALLENGE_MODE_END,2814,1,20,899999",903000);assert(c.active());
    send("CHALLENGE_MODE_END,2813,1,20,1852493,488.446,3893.029",1830611);
    assert(c.finished && c.official && c.frozenMs==1852493 && c.result=="In time");
    tr.tick(1850610,1850610);assert(c.present);tr.tick(1850611,1850611);assert(!c.present);
    tr={};send(key);assert(c.overtime(2048001));
    send("CHALLENGE_MODE_END,2813,1,20,2052000",2053000);
    assert(c.result=="Overtime" && c.official && c.elapsed(3000000)==2052000);
    for(int lvl:{5,6,11,12}){
        tr={};send("CHALLENGE_MODE_START,\"Any\",9999,999,"+std::to_string(lvl)+",[9,10]");
        send(died,11000);assert(c.limit==0 && c.deaths==1&&c.penalty==penaltySeconds(lvl,false));
        send("ZONE_CHANGE,0,\"Outside\",0",12000);assert(c.finished && c.result=="Left instance");
    }
    for(int diff:{17,14,15,16}){
        tr={};auto tier=std::to_string(diff);
        send("ZONE_CHANGE,777,\"Raid, Name\","+tier);
        send("ENCOUNTER_START,222,\"Encounter\","+tier+",20,777",1000,2000);
        assert(c.active()&&c.raid=="Raid, Name" && c.elapsed(3000)==2000 && *tierName(diff));
        send("ENCOUNTER_END,223,\"Wrong\","+tier+",20,1,9000",10000);
        assert(c.active());send("ENCOUNTER_END,222,\"Encounter\","+tier+",20,0,9910",11000);
        assert(c.finished && c.result=="Wipe" && c.frozenMs==9910);
    }
    tr={};send("ENCOUNTER_START,3492,\"Ula'tek\",16,20,3004");
    assert(c.raid=="The Venomous Abyss");send("ENCOUNTER_END,3492,\"Ula'tek\",16,20,1,145025",145020);
    assert(c.result=="Kill" && c.frozenMs==145025);
    tr={};send(key,0,31000);assert(!c.present);send(key);tr.tick(421000,0);assert(c.finished);
    tr={};send(key);send("COMBAT_LOG_VERSION,22",1000);assert(c.finished);
    Demo demo;demo.toggle(false,0);assert(demo.example.elapsed(0)==277000);
    demo.toggle(true,100);assert(demo.example.elapsed(100)==814000);
    demo.tick(5100);assert(demo.example.elapsed(5100)==834000);
    demo.tick(60100);assert(!demo.example.present);
    Decoder d;auto row=day+died+"\n";int n=0;
    for(char b:row)d.feed(string_view(&b,1),[&](Event e){assert(e.kind==Kind::Death);++n;});
    assert(n==1);
    puts("PASS: four tiers, zones, boss events inside keys, all eight timers, deaths, boundaries, feigns, clock correction, demos.");
}
void replay(const wchar_t *path){
    std::ifstream f(std::filesystem::path(path),std::ios::binary);assert(f);
    std::vector<char> buffer(256*1024);Decoder decoder;Tracker tr;
    int raids=0,ends=0,keys=0,results=0;
    auto push=[&](const Event& e){
        auto &c=tr.live;
        if(e.kind==Kind::Raid && *tierName(e.difficulty))++raids;
        if(e.key())++keys;
        bool active=c.active();auto estimate=c.elapsed(e.stamp);
        tr.event(e,e.stamp,e.stamp);
        if(active&&c.finished&&c.official){
            assert(c.frozenMs==e.durationMs || !e.durationMs);
            if(c.key()){
                printf("  %s +%d, %d deaths, +%ds, estimate %.3fs, official %.3fs, error %.3fs\n",
                    c.pull.name.c_str(),c.pull.level,c.deaths,c.penalty,estimate/1000.,c.frozenMs/1000.,(estimate-c.frozenMs)/1000.);
                ++results;
            }else ++ends;
        }
    };
    while(f){f.read(buffer.data(),buffer.size());decoder.feed(string_view(buffer.data(),f.gcount()),push);}
    assert(f.eof());printf("  raid starts %d, results %d, key starts %d, completions %d\n",raids,ends,keys,results);
}
int wmain(int argc,wchar_t **argv){
    test();
    for(int i=1;i<argc;++i)replay(argv[i]);
    return 0;
}
