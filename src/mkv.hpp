// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "metadata.hpp"
#include <bit>

namespace rl {
struct RecordingInfo {
    Video video{};
    i64 created=0,duration=0;
    uint64_t bytes=0,modified=0;
};

// Inspect a bounded Matroska header. No decoder, encoder or shell is started.
namespace mkv {
struct Part { uint64_t id; string_view value; };
inline uint64_t integer(string_view s){
    require(!s.empty()&&s.size()<=8,"Invalid MKV number");
    uint64_t result=0;
    for(unsigned char b:s)result=(result<<8)|b;
    return result;
}
inline uint64_t vint(string_view& s,bool id){
    require(!s.empty()&&s.front()!=0,"Invalid MKV field");
    unsigned mask=128,n=1;
    while(!(mask&uint8_t(s.front()))){mask>>=1;++n;}
    require(n<=s.size()&&(!id||n<=4),"Truncated MKV field");
    uint64_t value=integer(s.substr(0,n));s.remove_prefix(n);
    return id?value:value&((1ULL<<(7*n))-1);
}
inline Part next(string_view& s){
    auto id=vint(s,true),size=vint(s,false);
    // Only the segment and media clusters may exceed our read window.
    if(id==0x18538067||id==0x1f43b675)size=std::min<uint64_t>(size,s.size());
    require(size<=s.size(),"Incomplete MKV header");
    auto value=s.substr(0,size);s.remove_prefix(size);return {id,value};
}
inline string_view field(string_view s,uint64_t id){
    while(!s.empty()){auto p=next(s);if(p.id==id)return p.value;}
    return {};
}
inline RecordingInfo inspect(const fs::path& path){
    WIN32_FILE_ATTRIBUTE_DATA stat{};
    require(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&stat)!=0 &&
            !(stat.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)),"Original unavailable");
    auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    RecordingInfo info{};
    info.created=i64(ticks(stat.ftCreationTime)/10000)-11644473600000LL;
    info.modified=ticks(stat.ftLastWriteTime);
    info.bytes=(uint64_t(stat.nFileSizeHigh)<<32)|stat.nFileSizeLow;
    std::ifstream f(path,std::ios::binary);
    string buffer(size_t(std::min<uint64_t>(info.bytes,256*1024)),0);
    require(!buffer.empty()&&bool(f.read(buffer.data(),buffer.size())),"Cannot read original");
    string_view data=buffer;
    require(next(data).id==0x1a45dfa3,"Expected an OBS MKV");
    auto segment=field(data,0x18538067);
    auto meta=field(segment,0x1549a966),tracks=field(segment,0x1654ae6b);
    auto duration=field(meta,0x4489),scale=field(meta,0x2ad7b1);
    require(duration.size()==4||duration.size()==8,"MKV duration missing");
    double value=duration.size()==8?std::bit_cast<double>(integer(duration)):
                                    double(std::bit_cast<float>(uint32_t(integer(duration))));
    value*=double(scale.empty()?1000000:integer(scale))/1000000.;
    require(std::isfinite(value)&&value>0&&value<86400000,"Invalid MKV duration");
    info.duration=std::llround(value);
    while(!tracks.empty()){
        auto entry=next(tracks);
        if(entry.id!=0xae||integer(field(entry.value,0x83))!=1)continue;
        auto video=field(entry.value,0xe0),codec=field(entry.value,0x86);
        auto w=integer(field(video,0xb0)),h=integer(field(video,0xba));
        auto period=integer(field(entry.value,0x23e383));
        require(w>0&&h>0&&w<=16384&&h<=16384&&period>=1000000&&period<=1000000000,"Invalid MKV video format");
        // An archived video identifies its codec, not the hardware that encoded it.
        string encoding=codec=="V_MPEG4/ISO/AVC"?"h264":codec=="V_MPEGH/ISO/HEVC"?"hevc":codec=="V_AV1"?"av1":"";
        require(!encoding.empty(),"Unsupported MKV codec");
        info.video={encoding,unsigned(w),unsigned(h),int(std::lround(1e9/double(period)))};
        return info;
    }
    throw std::runtime_error("Missing MKV video track");
}
} // namespace mkv
} // namespace rl
