// SPDX-License-Identifier: GPL-2.0-or-later
// Local test. argv[1] is OBS bin; optionally supply a combat log, video, and target event time.
#include "../src/frontend.hpp"
#include <cassert>
using namespace rl;
static void sample(const fs::path &file,const string &content){
    std::ofstream s(file,std::ios::binary);s<<content;s.close();assert(s);
}
static void duplicate(Job j,std::atomic_bool &quit){
    bool caught=false;
    try{publish(j,quit);}catch(const std::exception&){caught=true;}
    assert(caught);
}
int wmain(int argc,wchar_t **argv){
    assert(argc==2||argc==5);
    SetDllDirectoryW(argv[1]);
    assert(LoadLibraryW(join(argv[1],L"obs-frontend-api.dll").c_str()));
    assert(LoadLibraryW(join(argv[1],L"Qt6Widgets.dll").c_str()));
    assert(api.resolve());
    auto base=fs::absolute(fs::path("build")/("test-"+uuid()));
    auto retail=base/L"Recorded videos"/L"warcraft-live";
    assert(fs::create_directories(retail));
    auto config=base/L"archon-app-2026-10-09.000.log";
    auto configured="[info]  [Video] start {\"gameVersionId\":\"warcraft-live\",\"outputDirectoryPath\":"+quote(utf8(retail.parent_path()))+"}\r\n";
    sample(config,configured);
    assert(discover(base)==retail);
    sample(config,configured+"[Video] test {\"gameVersionId\":\"warcraft-live\",\"outputDirectoryPath\":\"Z:\\\\missing-test-folder\"}\n");
    assert(discover(base).empty());
    sample(config,"[Video] Starting recording {\"videoOutputDirectoryPath\":"+quote(utf8(retail))+"}\n");
    assert(discover(base)==retail && retailFolder(retail)==retail);
    assert(retailFolder(L"\\\\server\\share").empty());
    std::atomic_bool quit=false;
    Job job{false,retail.parent_path(),base/L"sample.mkv"};
    sample(job.source,"custom folder test");
    publish(job,quit);duplicate(job,quit);
    assert(fs::exists(job.source)&&fs::file_size(retail.parent_path()/L"sample.mkv")==18);
    job.archon=true;job.dir=retail;
    duplicate(job,quit);assert(fs::is_empty(retail));
    Roster roster{{{"Player-1","Mage-Arcane","Example-Realm"}},"Player-1"};
    Event e{Kind::Raid,1750000000000,3492,16,0,3004,"Example Boss",20,0,1750000020000};
    Video video{"obs_nvenc_h264_tex",1920,1080,60};
    {
        Settings prefs;Exporter worker;wstring status;Frontend host{prefs,worker,status};
        host.onBegin(e);
        host.folderDetected(retail.wstring());
        assert(!host.own->archon&&!host.own->pendingFolder&&host.own->dir.empty());
        prefs.archon=true;prefs.automatic=true;host.onBegin(e);
        assert(host.own->pendingFolder&&host.own->dir.empty());
        auto stoppedEarly=*host.own;
        host.folderDetected(retail.wstring());host.folderDetected(base.wstring());
        assert(host.own->dir==retail.wstring()&&!host.own->pendingFolder);
        resolvePending(stoppedEarly,base.wstring());
        assert(stoppedEarly.dir==retail.wstring());
        host.onBegin(e);bool failed=false;
        try{resolvePending(*host.own,retail.wstring());}catch(const std::runtime_error&){failed=true;}
        assert(failed&&host.own->dir.empty());
        prefs.automatic=false;prefs.archonDir=retail.wstring();host.onBegin(e);
        host.folderDetected(base.wstring());
        assert(host.own->dir==retail.wstring()&&!host.own->pendingFolder);
        puts("PASS: Archon discovery during a recording, early stop, unavailable folder, custom isolation and pinned path.");
    }
    for(int tier:difficulties){
        e.difficulty=tier;auto d=describe(e,video,e.stamp+150,roster);
        DataRef obj{api.json(d.json.c_str())};assert(obj.ptr&&d.json.find("\"startTimeOffsetMs\":-150")!=string::npos);
    }
    e.kind=Kind::Key;e.map=2813;e.size=5;e.level=25;e.name="Murder Row";
    auto m=describe(e,video,e.stamp+500,roster);
    assert(m.json.find("12813")!=string::npos && m.json.find("Murder Row +25")!=string::npos);
    api.streaming=[](){return true;};api.active=[](){return true;};
    api.streamOutput=[](){return (void*)1;};api.recordOutput=api.streamOutput;
    api.encoder=[](void* p){return p;};api.releaseOutput=[](void*){};
    assert(encoderStatus()==Encoding::Shared);
    api.recordOutput=[](){return (void*)2;};assert(encoderStatus()==Encoding::Dedicated);
    api.recordOutput=[]()->void*{return nullptr;};assert(encoderStatus()==Encoding::Unknown);
    api.active=[](){return false;};assert(encoderStatus()==Encoding::Stream);
    api.streaming=api.active;assert(encoderStatus()==Encoding::Idle);
    api.active=[](){return true;};assert(encoderStatus()==Encoding::Record);
    puts("PASS: local path detection, unavailable newest folder, custom copy, duplicate protection, incomplete event, metadata, encoder comparison.");
    // Dispatch through the live code path with fake frontend calls and a real worker.
    {
        Settings prefs;prefs.file.clear();prefs.customDir=base.wstring();
        static string src;src=utf8((retail.parent_path()/L"sample.mkv").wstring());
        api.recordOutput=[](){return (void*)1;};
        api.encoder=[](void*)->void*{return nullptr;};
        api.settings=[](void*){return api.json(("{\"path\":"+quote(src)+"}").c_str());};
        api.last=[](){return src.data();};api.freeMem=[](void*){};
        wstring status;Exporter worker;Frontend host{prefs,worker,status};
        fs::remove(job.source);
        host.onBegin(e);assert(host.active());
        api.active=[](){return false;};host.onEnd(e);
        for(int i=0;i<100 && !fs::exists(job.source);++i)Sleep(30);
        worker.shutdown();assert(fs::file_size(job.source)==18);
        assert(fs::exists(retail.parent_path()/L"sample.mkv"));
        puts("PASS: tracked source, simulated OBS stop and background custom export.");
    }
    if(argc==5){
        auto found=discover(logFolder());
        printf("Read-only discovery: %s\n",utf8(found).c_str());
        std::ifstream log(fs::path(argv[2]),std::ios::binary);
        assert(log);
        string line;bool started=false;
        while(log){
            auto offset=log.tellg();if(!std::getline(log,line))break;
            if(line.find(" ENCOUNTER_")==string::npos && line.find(" CHALLENGE_MODE_")==string::npos)continue;
            auto p=parse(line);if(!p)continue;
            if(!started && (p->key()||p->kind==Kind::Raid) && line.find(utf8(argv[4]))!=string::npos){
                job.pull=*p;job.pull.logOffset=offset;job.pull.logPath=argv[2];started=true;
            }else if(started && (job.pull.key()?p->kind==Kind::KeyEnd:p->kind==Kind::RaidEnd)){
                job.pull.endTime=p->stamp;job.pull.result=p->result;break;
            }
        }
        assert(started && job.pull.endTime);
        job.started=job.pull.stamp+28;job.source=argv[3];job.video=video;
        auto players=readRoster(job.pull);
        printf("Roster %zu, pov %s\n",players.rows.size(),players.pov.empty()?"missing":"identified");
        if(wstring(argv[3])==L"--metadata"){
            auto replay=describe(job.pull,video,job.started,players);
            DataRef obj{api.json(replay.json.c_str())};assert(obj.ptr);
            sample(base/"metadata.json",replay.json);
            puts("PASS: real log, metadata only.");return 0;
        }
        publish(job,quit);duplicate(job,quit);
        printf("PASS: real log and OBS remux. Scratch test folder %s\n",utf8(base.filename()).c_str());
    }else{
        assert(fs::remove(retail.parent_path()/"sample.mkv"));
        assert(fs::remove(job.source));assert(fs::remove(config));
        assert(fs::remove(retail));assert(fs::remove(retail.parent_path()));assert(fs::remove(base));
    }
    return 0;
}
