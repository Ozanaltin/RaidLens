// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "adapter.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <cmath>
namespace rl {
namespace fs=std::filesystem;
using std::to_string;
inline void require(bool ok,const char* note){if(!ok)throw std::runtime_error(note);}
inline string utf8(const wstring &s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    string out(n,' ');if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);
    return out;
}
inline string quote(string_view s){
    string out="\"";
    for(unsigned char c:s){
        if(c<32){char esc[8];snprintf(esc,sizeof(esc),"\\u%04x",unsigned(c));out+=esc;}
        else{if(c=='"'||c=='\\')out+='\\';out+=char(c);}
    }
    return out+"\"";
}
inline string identity(int id,string name){
    return "{\"id\":"+to_string(id)+",\"name\":"+quote(name)+"}";
}
inline string specName(int spec){
    switch(spec){
    case 62:return "Mage-Arcane";case 63:return "Mage-Fire";case 64:return "Mage-Frost";
    case 71:return "Warrior-Arms";case 72:return "Warrior-Fury";case 73:return "Warrior-Protection";
    case 65:return "Paladin-Holy";case 66:return "Paladin-Protection";case 70:return "Paladin-Retribution";
    case 253:return "Hunter-BeastMastery";case 254:return "Hunter-Marksmanship";case 255:return "Hunter-Survival";
    case 259:return "Rogue-Assassination";case 260:return "Rogue-Outlaw";case 261:return "Rogue-Subtlety";
    case 256:return "Priest-Discipline";case 257:return "Priest-Holy";case 258:return "Priest-Shadow";
    case 250:return "DeathKnight-Blood";case 251:return "DeathKnight-Frost";case 252:return "DeathKnight-Unholy";
    case 262:return "Shaman-Elemental";case 263:return "Shaman-Enhancement";case 264:return "Shaman-Restoration";
    case 265:return "Warlock-Affliction";case 266:return "Warlock-Demonology";case 267:return "Warlock-Destruction";
    case 268:return "Monk-Brewmaster";case 269:return "Monk-Windwalker";case 270:return "Monk-Mistweaver";
    case 102:return "Druid-Balance";case 103:return "Druid-Feral";case 104:return "Druid-Guardian";case 105:return "Druid-Restoration";
    case 577:return "DemonHunter-Havoc";case 581:return "DemonHunter-Vengeance";case 1480:return "DemonHunter-Devourer";
    case 1467:return "Evoker-Devastation";case 1468:return "Evoker-Preservation";case 1473:return "Evoker-Augmentation";

    default:return {};
    }
}
struct Player {string guid,type,name;};
struct Roster {
    std::vector<Player> rows;
    string pov;
    void observe(string_view s,bool namesOnly=false){
        auto ci=s.find(" COMBATANT_INFO,");
        if(ci!=s.npos && ci<48){
            if(namesOnly)return;
            s.remove_prefix(ci+16);
            auto guid=string(s.substr(0,s.find(',')));
            if(!guid.starts_with("Player-") || guid.size()>60)return;
            for(int n=0;n<24;n++){auto i=s.find(',');if(i==s.npos)return;s.remove_prefix(i+1);}
            string type=specName(number(string(s.substr(0,s.find(',')))));
            if(rows.size()<40 && !type.empty() && std::none_of(rows.begin(),rows.end(),[&](const Player& p){return p.guid==guid;}))
                rows.push_back({guid,type,{}});
            return;
        }
        s=s.substr(0,700);
        size_t pos=0;
        while((pos=s.find("Player-",pos))!=s.npos){
            auto a=pos;pos+=7;
            auto b=s.find(',',a);if(b==s.npos || b-a>60 || s.substr(b,2)!=",\"")continue;
            auto c=s.find("\",0x",b+2);if(c==s.npos || c-b>140)continue;
            unsigned flags=0;
            auto f=s.substr(c+4);
            auto parsed=std::from_chars(f.data(),f.data()+f.size(),flags,16);
            if(parsed.ec!=std::errc() || parsed.ptr==f.data()+f.size() || *parsed.ptr!=',')continue;
            for(auto &row:rows)if(row.guid==s.substr(a,b-a)){
                if(!namesOnly||row.name.empty())row.name=s.substr(b+2,c-b-2);
                if(!namesOnly && (flags & 1))pov=row.guid;
                break;
            }
        }
    }
    bool ready(int size)const{
        return !pov.empty() && int(rows.size())>=size &&
            std::all_of(rows.begin(),rows.end(),[](const Player& p){return !p.name.empty();});
    }
    string players(int &actor,string &character)const{
        string json="[";
        int i=0;actor=0;
        for(auto &p:rows){
            auto dash=p.name.find('-');if(dash==0||dash==p.name.npos||dash+1>=p.name.size())continue;
            auto name=p.name.substr(0,dash);
            if(i)json+=',';
            ++i;
            if(p.guid==pov){actor=i;character=name;}
            json+="{\"actorId\":"+to_string(i)+",\"name\":"+quote(name)+",\"serverName\":"+
                quote(p.name.substr(dash+1))+",\"fullType\":"+quote(p.type)+"}";
        }
        require(actor!=0,"Missing POV in advanced log");
        return json+"]";
    }
};
inline Roster readRoster(const Event &e){
    std::ifstream in(fs::path(e.logPath),std::ios::binary);
    require(bool(in),"Combat log unavailable");
    in.seekg(e.logOffset);
    Roster r;bool found=false;
    string line;size_t bytes=0;
    while(bytes<32*1024*1024 && std::getline(in,line)){
        bytes+=line.size()+1;
        auto head=string_view(line).substr(0,60);
        if(!found){
            if(head.find(e.key()?"CHALLENGE_MODE_START,":"ENCOUNTER_START,")==head.npos)continue;
            auto start=parse(line);
            found=start && start->stamp==e.stamp && start->id==e.id && start->kind==e.kind;
            continue;
        }
        if(head.find("COMBAT_LOG_VERSION,")!=head.npos || head.find("CHALLENGE_MODE_")!=head.npos ||
           (!e.key() && head.find("ENCOUNTER_")!=head.npos))break;
        if(line.find("Player-")==line.npos)continue;
        r.observe(line);
        if(r.ready(e.size))break;
    }
    require(found,"Pull missing from combat log");
    // Short wipes may have no named actions for some roster members.
    // Only fill missing names for GUIDs already in this pull. Never inherit the POV or a spec.
    if(std::any_of(r.rows.begin(),r.rows.end(),[](auto &p){return p.name.empty();}) && e.logOffset>0){
        i64 len=std::min<i64>(e.logOffset,2*1024*1024);
        in.clear();in.seekg(e.logOffset-len);
        string earlier(size_t(len),' ');in.read(earlier.data(),len);earlier.resize(in.gcount());
        string_view prev=earlier;
        while(!prev.empty()){
            auto pos=prev.rfind('\n');
            auto item=prev.substr(pos+1);
            if(item.find("Player-")!=item.npos)r.observe(item,true);
            if(pos==prev.npos)break;
            prev=prev.substr(0,pos);
        }
    }
    return r;
}
struct Video {string encoder;unsigned width=0,height=0;int fps=0;};
struct Replay {wstring stem;string json;};
inline string uuid(){
    GUID g{};require(SUCCEEDED(CoCreateGuid(&g)),"Cannot create replay ID");
    wchar_t s[48]{};StringFromGUID2(g,s,48);
    return utf8(wstring(s+1,36));
}
inline int dungeonId(int map){
    // Verified against local Midnight Season 2 metadata. IDs are not linear.
    switch(map){
        case 2813:return 12813;case 2825:return 12825;case 2859:return 12859;
        case 2521:return 112521;case 1877:return 61877;case 2923:return 12923;
        case 1762:return 61762;case 2993:return 12993;default:return 0;
    }
}
inline Replay describe(const Event &e,const Video &v,i64 started,const Roster &roster){
    require(e.endTime>e.stamp && (e.result==0||e.result==1),"No confirmed end in log");
    require(v.width&&v.height&&v.fps>0&&!v.encoder.empty(),"Missing video properties");
    require(e.size>0 && e.size<=40,"Unknown group size");
    int actor=0;string character;
    auto players=roster.players(actor,character);
    string zone,difficulty,title,kind,level="null",tier;
    int encounter=e.id;
    if(e.key()){
        encounter=dungeonId(e.map);
        require(encounter>0,"Unsupported dungeon mapping");
        zone=identity(55,"Mythic+ Season 2");
        difficulty=identity(10,"Dungeon");title=e.title();
        kind=R"({"id":"mythic-plus","name":"Mythic+"})";
        level=identity(e.level,"+"+to_string(e.level));
    }else{
        require(e.map==3004,"Unsupported raid mapping");
        zone=identity(53,"The Venomous Abyss");
        int id=0;
        switch(e.difficulty){
        case 17:id=1;tier="LFR";break;case 14:id=3;tier="Normal";break;
        case 15:id=4;tier="Heroic";break;case 16:id=5;tier="Mythic";break;
        default:throw std::runtime_error("Unsupported raid tier");
        }
        title=tier+" "+e.name;difficulty=identity(id,tier);
        kind=R"({"id":"raids","name":"Raids"})";
    }
    std::time_t sec=(e.stamp+500)/1000;std::tm tm{};
    localtime_s(&tm,&sec);
    char date[32];std::strftime(date,sizeof(date),"%Y-%m-%d %H-%M-%S",&tm);
    wstring stem=wide(string(date)+" - "+character+" - "+e.name+" - "+(e.key()?"":tier+" - ")+(e.result?"Kill":"Wipe"));
    std::erase_if(stem,[](wchar_t c){return c<32 || wcschr(L"<>:\"/\\|?*",c)!=nullptr;});
    require(stem.size()<=150,"Replay title too long");
    string json=R"({"version":2,"fight":{"name":)"+quote(title)+",\"contentType\":"+kind+
        ",\"zone\":"+zone+",\"difficulty\":"+difficulty+",\"size\":"+identity(e.size,to_string(e.size)+"-Player")+
        ",\"encounter\":"+identity(encounter,e.name)+",\"level\":"+level+",\"startTime\":"+to_string(e.stamp)+
        ",\"endTime\":"+to_string(e.endTime)+",\"isKill\":"+(e.result?"true":"false")+",\"players\":"+players+
        R"(,"serverFight":null,"serverFightLastUpdated":null},"videos":[{"id":)"+quote(uuid())+
        R"(,"kind":"recording","actorId":)"+to_string(actor)+R"(,"source":"disk","key":)"+quote(utf8(stem)+".mp4")+
        ",\"startTimeOffsetMs\":"+to_string(e.stamp-started)+
        R"(,"serverVideo":null,"serverVideoLastUpdated":null,"isFavorited":false,"videoProperties":{"encoder":)"+
        quote(v.encoder)+",\"width\":"+to_string(v.width)+",\"height\":"+to_string(v.height)+",\"fps\":"+to_string(v.fps)+"}}]}";
    return {stem,json};
}
} // namespace rl
