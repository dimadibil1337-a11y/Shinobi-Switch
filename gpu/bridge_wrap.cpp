#include "GS/Renderers/Vulkan/GSDeviceVK.h"
#include "rrv_pcsx2_gs_bridge.h"
#include "gpu35_vk.h"
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
extern "C" RrvPcsx2GsBridge* __real_rrv_pcsx2_gs_bridge_create(const RrvPcsx2GsBridgeConfig*,RrvPcsx2GsBridgeCapabilities*,char*,uint32_t);
extern "C" void __real_rrv_pcsx2_gs_bridge_destroy(RrvPcsx2GsBridge*);
extern "C" int __real_rrv_pcsx2_gs_bridge_vsync(RrvPcsx2GsBridge*,const uint64_t*,uint64_t,uint32_t,char*,uint32_t);
namespace {bool gpu_owner=false;}
extern "C" RrvPcsx2GsBridge* __wrap_rrv_pcsx2_gs_bridge_create(const RrvPcsx2GsBridgeConfig*c,RrvPcsx2GsBridgeCapabilities*cap,char*e,uint32_t n){auto*p=__real_rrv_pcsx2_gs_bridge_create(c,cap,e,n);gpu_owner=false;if(!p||!cap||!cap->renderer_name)return p;const char* v=std::getenv("PS2X_VU1_GPU");struct stat st{};bool requested=v?std::strcmp(v,"1")==0:stat("sdmc:/switch/Shinobi/gpu-vu",&st)==0;const char* renderer=cap->renderer_name;if(requested&&std::strstr(renderer,"PCSX2 Vulkan")&& !std::strstr(renderer,"framegen")){auto*vk=GSDeviceVK::GetInstance();if(vk)gpu_owner=vu35::gpuOpen(vk->GetDevice(),vk->GetPhysicalDevice(),vk->GetGraphicsQueueFamilyIndex());}return p;}
extern "C" int __wrap_rrv_pcsx2_gs_bridge_vsync(RrvPcsx2GsBridge*p,const uint64_t*r,uint64_t f,uint32_t parity,char*e,uint32_t n){int ret=__real_rrv_pcsx2_gs_bridge_vsync(p,r,f,parity,e,n);if(ret&&gpu_owner)vu35::gpuPump();return ret;}
extern "C" void __wrap_rrv_pcsx2_gs_bridge_destroy(RrvPcsx2GsBridge*p){if(gpu_owner){vu35::gpuClose();gpu_owner=false;}__real_rrv_pcsx2_gs_bridge_destroy(p);}
