// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/updates.hpp"
#include <cassert>
using namespace rl;
using namespace rl::updates;
static string bytes="PK\x03\x04" "example";
static string release="RL1 1.2.10 "+string(40,'a')+" "+digest(bytes);
static fs::path tmp;
static int calls=0;
static string fake(const wstring& url,size_t limit,const std::atomic_bool&){
    ++calls;
    if(url==feed){assert(limit==256);return release;}
    assert(url==L"/Ozanaltin/RaidLens/"+wstring(40,L'a')+L"/RaidLens-1.2.10-win64.zip"&&limit==archiveLimit);
    return bytes;
}
static void finish(Updater& u){
    for(int n=0;n<1000;++n){if(u.poll(50,day*10))return;Sleep(2);}
    assert(false);
}
int wmain(){
    assert(digest("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(*numbers("1.20.0")>*numbers("1.3.99"));
    for(auto bad:{"","1","1.0","v1.2.3","01.3.2","1.-1.2","1.0.0.0","1.2.0/../","999999.1.1","0.5.1-pre"})assert(!numbers(bad));
    assert(!updates::parse("RL1 1.0.0 https://example.com")&&!updates::parse(release+" more")&&!updates::parse(release+"\n\n"));
    assert(!updates::parse(release.substr(0,10)+"/"+release.substr(11)));
    auto r=*updates::parse(release+"\r\n");
    assert(r.newer()&&r.digest==digest(bytes));
    tmp=fs::absolute("build")/("check-update-"+to_string(GetCurrentProcessId())+"-"+to_string(mono()));
    assert(fs::create_directory(tmp));
    auto file=(tmp/L"settings.ini").wstring();
    Updater u;u.init(file,100);u.fetch=fake;u.downloads=[](){return tmp;};
    assert(!u.due(60099,day*10)&&u.due(60100,day*10));
    assert(!u.start(true)&&u.start()&&!u.start());finish(u);
    assert(calls==1&&u.available()&&u.status==Status::Available&&u.saved.empty());
    Updater again;again.init(file,100);
    assert(again.available()&&!again.due(70000,day*11-1)&&again.due(70000,day*11)&&again.due(70000,day*9));
    assert(!u.due(70000,day*10+1));
    bytes+="tampered";
    assert(u.start(true));finish(u);
    assert(u.status==Status::DownloadFailed&&!fs::exists(tmp/r.file()));
    bytes.resize(bytes.size()-8);
    assert(u.start(true));finish(u);
    assert(u.status==Status::Ready&&u.saved==tmp/r.file()&&fs::file_size(u.saved)==bytes.size());
    std::atomic_bool cancel{false};
    assert(saveZip(tmp,r,bytes,cancel).empty());
    assert(fs::remove(u.saved));
    release="RL1 1.2.11 "+string(40,'a')+" "+digest(bytes);
    auto before=calls;
    assert(u.start(true));finish(u);
    assert(calls==before+1&&u.status==Status::Available&&u.offer->tag=="1.2.11");
    release="RL1 "+string(version)+" "+string(40,'a')+" "+digest(bytes);
    assert(u.start());finish(u);
    assert(u.status==Status::Current&&!u.available()&&!u.start(true));
    u.fetch=[](const wstring&,size_t,const std::atomic_bool&)->string{throw 1;};
    assert(u.start());finish(u);
    assert(u.status==Status::Failed);
    u.fetch=[](const wstring&,size_t,const std::atomic_bool& c){while(!c)Sleep(1);return string();};
    assert(u.start());u.interrupt();finish(u);
    assert(!u.busy()&&u.start());u.shutdown();
    fs::remove(tmp/L"updates.ini");assert(fs::remove(tmp));
    puts("PASS: version checks, feed validation, daily cache, tampering, ZIP verification, no overwrite, retries, cancellation.");
}
