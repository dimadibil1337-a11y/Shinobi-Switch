// SPDX-License-Identifier: GPL-3.0-or-later
// Native Horizon implementations for PCSX2 Vulkan's standalone host hooks.
// Source-equivalent semantics from pinned PCSX2 GS.cpp/FileSystem.cpp.
#include "Config.h"
#include "GS/GS.h"
#include "Host.h"
#include "BuildVersion.h"
#include "common/FileSystem.h"
#include "common/HostSys.h"
#include <algorithm>
#include <cstdio>
#include <sys/stat.h>
#include <optional>
#include <string>
#include <vector>
std::optional<bool> Pcsx2Config::GSOptions::TriStateToOptionalBoolean(int value){
    if(value<0)return std::nullopt;
    return value!=0;
}
std::string Host::TranslateToString(std::string_view,std::string_view msg){return std::string(msg);}
u32 GSGetMaxUpscaleMultiplier(u32 max_texture_size){return std::max(max_texture_size/1280u,1u);}
std::string GetDefaultAdapter(){return "(Default)";}
namespace BuildVersion {int GitTagHi=0,GitTagMid=3,GitTagLo=2;}
u32 ShortSpin(){
    const u64 freq=GetTickFrequency(),start=GetCPUTicks();
    const u64 ticks=std::max<u64>(1,(freq+1999999u)/2000000u);
    while(GetCPUTicks()-start<ticks)__asm__ __volatile__("yield");
    return static_cast<u32>(std::max<u64>(1,(GetCPUTicks()-start)*1000000000ull/freq));
}
std::optional<std::vector<u8>> FileSystem::ReadBinaryFile(const char* filename){
    auto fp=OpenManagedCFile(filename,"rb");if(!fp)return std::nullopt;
    if(std::fseek(fp.get(),0,SEEK_END)!=0)return std::nullopt;
    const long size=std::ftell(fp.get());if(size<0||size>128L*1024L*1024L)return std::nullopt;
    if(std::fseek(fp.get(),0,SEEK_SET)!=0)return std::nullopt;
    std::vector<u8> bytes(static_cast<size_t>(size));
    if(size&&std::fread(bytes.data(),1,bytes.size(),fp.get())!=bytes.size())return std::nullopt;
    return bytes;
}
bool FileSystem::WriteBinaryFile(const char* filename,const void* data,size_t bytes){
    if(!filename||(!data&&bytes))return false;
    FILE*f=std::fopen(filename,"wb");if(!f)return false;
    const bool wrote=!bytes||std::fwrite(data,1,bytes,f)==bytes;
    const int closed=std::fclose(f);return wrote&&closed==0;
}
bool FileSystem::StatFile(const char* path,FILESYSTEM_STAT_DATA* sd){
    if(!path||!*path||!sd)return false;struct stat st{};
    if(stat(path,&st)!=0)return false;
    sd->CreationTime=st.st_ctime;sd->ModificationTime=st.st_mtime;sd->Attributes=S_ISDIR(st.st_mode)?FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY:0u;
    sd->Size=S_ISREG(st.st_mode)?st.st_size:0;return true;
}
