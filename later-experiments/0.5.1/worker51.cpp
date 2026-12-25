#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <algorithm>
struct R5900Context;class PS2Runtime;
namespace {
#ifdef __SWITCH__
constexpr const char* dir="sdmc:/switch/Shinobi/";
#else
constexpr const char* dir="./";
#endif
bool marker(const char* name){char p[192];std::snprintf(p,sizeof p,"%s%s",dir,name);if(auto*f=std::fopen(p,"rb")){std::fclose(f);return true;}return false;}
FILE* logFile(){char p[192];std::snprintf(p,sizeof p,"%siop51-frame.log",dir);return std::fopen(p,"a");}
uint64_t nowNs(){return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
thread_local bool workerEnabled=false;
struct Hist{uint64_t n=0,sum=0,max=0;uint32_t bins[251]{};void add(uint64_t ns){++n;sum+=ns;max=std::max(max,ns);++bins[std::min<uint64_t>(250,(ns+999999)/1000000)];}unsigned p95()const{if(!n)return 0;uint64_t s=0;for(unsigned i=0;i<251;i++){s+=bins[i];if(s>=(n*95+99)/100)return i;}return 250;}};
struct Trace{uint64_t start=0,ready=0,swap=0,sync=0,lastLog=0;uint32_t self=0;Hist work{},frame{},readyToSwap{},syncToSwap{};uint64_t frames=0,swaps=0,already=0,pending=0;};thread_local Trace t;
uint32_t reg(R5900Context*c,unsigned off){uint32_t v;std::memcpy(&v,reinterpret_cast<uint8_t*>(c)+off,4);return v;}
uint32_t read32(uint8_t*m,uint32_t a,unsigned off){const uint32_t p=a&0x1fffffffu;if(!m||p<0x10000u||p>0x02000000u-off-4u)return ~0u;uint32_t v;std::memcpy(&v,m+p+off,4);return v;}
void printTrace(uint64_t now){if(!t.lastLog)t.lastLog=now;if(now-t.lastLog<5000000000ull)return;t.lastLog=now;if(auto*f=logFile()){std::fprintf(f,"[frame51] work_n=%llu work_avg_ms=%.2f work_p95_ms=%u frame_n=%llu gap_p95_ms=%u ready_to_swap_n=%llu ready_to_swap_p95_ms=%u sync_to_swap_p95_ms=%u real_swaps=%llu sync_already_swapped=%llu sync_pending=%llu\n",(unsigned long long)t.work.n,t.work.n?double(t.work.sum)/t.work.n/1e6:0.,t.work.p95(),(unsigned long long)t.frame.n,t.frame.p95(),(unsigned long long)t.readyToSwap.n,t.readyToSwap.p95(),t.syncToSwap.p95(),(unsigned long long)t.swaps,(unsigned long long)t.already,(unsigned long long)t.pending);std::fclose(f);}t.work={};t.frame={};t.readyToSwap={};t.syncToSwap={};t.swaps=t.already=t.pending=0;}
}
extern "C" void orig_iop(void*,void*) asm("__real__ZN4ps2x3iop6detail11IopEmulatorC1ERNS0_7IopHostE");
extern "C" void wrap_iop(void*,void*) asm("__wrap__ZN4ps2x3iop6detail11IopEmulatorC1ERNS0_7IopHostE");
extern "C" bool query_threaded(const void*) asm("_ZNK4ps2x3iop6detail11IopEmulator8threadedEv");
extern "C" void orig_deferral(void*,uint64_t,uint64_t,uint64_t) asm("__real__ZN4ps2x3iop12IopSubsystem11setDeferralEmmm");
extern "C" void wrap_deferral(void*,uint64_t,uint64_t,uint64_t) asm("__wrap__ZN4ps2x3iop12IopSubsystem11setDeferralEmmm");
void wrap_iop(void* self,void* host){
 const bool enable=marker("iop-thread"),disable=marker("iop-inline");
 if(enable||disable)setenv("PS2X_IOP_THREAD",disable?"0":"1",1);
 orig_iop(self,host);workerEnabled=query_threaded(self);
 if(auto*f=logFile()){std::fprintf(f,"[iop51] requested=%u inline_override=%u actual_threaded=%u\n",unsigned(enable),unsigned(disable),unsigned(workerEnabled));std::fclose(f);}
}
void wrap_deferral(void* self,uint64_t batch,uint64_t budget,uint64_t max){
 // Preserve old default, or select a smaller host work budget + 0.22ms
 // submission batch while retaining exactly the original 4ms backlog cap.
 bool opt=!workerEnabled&&marker("iop-batch")&&batch==2048u&&budget==1500000u&&max==147456u;
 if(opt){batch=8192u;budget=1000000u;}
 orig_deferral(self,batch,budget,max);
 if(auto*f=logFile()){std::fprintf(f,"[iop51] batch=%llu budget_ns=%llu max_iop_cycles=%llu tuned=%u threaded=%u\n",(unsigned long long)batch,(unsigned long long)budget,(unsigned long long)max,unsigned(opt),unsigned(workerEnabled));std::fclose(f);}
}
// All game wrappers are read-only and preserve the original calls. They
// diagnose quantization without changing guest VBlank or video parity.
#define DECL(F,N) extern "C" void orig_##F(uint8_t*,R5900Context*,PS2Runtime*) asm("__real_" N);extern "C" void wrap_##F(uint8_t*,R5900Context*,PS2Runtime*) asm("__wrap_" N)
DECL(start,"_Z34StartDraw__10GameSystemFv_0x23a1c0PhP12R5900ContextP10PS2Runtime");
DECL(ready,"_Z39ps2__VSyncCode__10GameSystemFv_0x23a2b0PhP12R5900ContextP10PS2Runtime");
DECL(sync,"_Z19sceGsSyncV_0x368c88PhP12R5900ContextP10PS2Runtime");
DECL(swap,"_Z23sceGsSwapDBuff_0x368c28PhP12R5900ContextP10PS2Runtime");
void wrap_start(uint8_t*m,R5900Context*c,PS2Runtime*r){if(reg(c,496)==0x2342a0){auto now=nowNs();if(t.start&&now>=t.start)t.frame.add(now-t.start);t.start=now;t.self=reg(c,64);t.ready=t.sync=0;printTrace(now);}orig_start(m,c,r);}
void wrap_ready(uint8_t*m,R5900Context*c,PS2Runtime*r){if(reg(c,496)==0x23a298&&t.start){auto now=nowNs();t.ready=now;if(now>=t.start)t.work.add(now-t.start);}orig_ready(m,c,r);}
void wrap_sync(uint8_t*m,R5900Context*c,PS2Runtime*r){if(reg(c,496)==0x23a33c&&t.self){t.sync=nowNs();auto cur=read32(m,t.self,0x8f4),pre=read32(m,t.self,0x8f0);if(cur==pre&&cur!=~0u)++t.already;else ++t.pending;}orig_sync(m,c,r);}
void wrap_swap(uint8_t*m,R5900Context*c,PS2Runtime*r){if(reg(c,496)==0x23d284){auto now=nowNs();++t.swaps;if(t.ready&&now>=t.ready){t.readyToSwap.add(now-t.ready);t.ready=0;}if(t.sync&&now>=t.sync){t.syncToSwap.add(now-t.sync);t.sync=0;}t.swap=now;}orig_swap(m,c,r);}
