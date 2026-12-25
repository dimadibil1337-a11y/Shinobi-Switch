#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
struct R5900Context{unsigned char data[2048]{};};class PS2Runtime{};
static bool active=false;static uint64_t batch0,budget0,max0;static unsigned calls=0;
extern "C" void orig_iop(void*,void*) asm("__real__ZN4ps2x3iop6detail11IopEmulatorC1ERNS0_7IopHostE");
void orig_iop(void*,void*){auto e=getenv("PS2X_IOP_THREAD");active=e&&e[0]=='1';}
extern "C" bool query_threaded(const void*) asm("_ZNK4ps2x3iop6detail11IopEmulator8threadedEv");bool query_threaded(const void*){return active;}
extern "C" void orig_deferral(void*,uint64_t,uint64_t,uint64_t) asm("__real__ZN4ps2x3iop12IopSubsystem11setDeferralEmmm");void orig_deferral(void*,uint64_t a,uint64_t b,uint64_t c){batch0=a;budget0=b;max0=c;}
extern "C" void wrap_iop(void*,void*) asm("__wrap__ZN4ps2x3iop6detail11IopEmulatorC1ERNS0_7IopHostE");extern "C" void wrap_deferral(void*,uint64_t,uint64_t,uint64_t) asm("__wrap__ZN4ps2x3iop12IopSubsystem11setDeferralEmmm");
#define D(F,N) extern "C" void orig_##F(uint8_t*,R5900Context*,PS2Runtime*) asm("__real_" N);void orig_##F(uint8_t*,R5900Context*,PS2Runtime*){++calls;}extern "C" void wrap_##F(uint8_t*,R5900Context*,PS2Runtime*) asm("__wrap_" N)
D(start,"_Z34StartDraw__10GameSystemFv_0x23a1c0PhP12R5900ContextP10PS2Runtime");D(ready,"_Z39ps2__VSyncCode__10GameSystemFv_0x23a2b0PhP12R5900ContextP10PS2Runtime");D(sync,"_Z19sceGsSyncV_0x368c88PhP12R5900ContextP10PS2Runtime");D(swap,"_Z23sceGsSwapDBuff_0x368c28PhP12R5900ContextP10PS2Runtime");
int main(int argc,char**argv){int mode=argc>1?atoi(argv[1]):0;unsetenv("PS2X_IOP_THREAD");if(mode==1||mode==3)std::ofstream("iop-thread");if(mode==2||mode==4)std::ofstream("iop-batch");if(mode==3)std::ofstream("iop-inline");if(mode==4)std::ofstream("iop-thread");wrap_iop(nullptr,nullptr);assert(active==(mode==1||mode==4));wrap_deferral(nullptr,2048,1500000,147456);assert(batch0==(mode==2?8192:2048));assert(budget0==(mode==2?1000000:1500000));assert(max0==147456);R5900Context c,copy;uint32_t r=0x2342a0;memcpy(c.data+496,&r,4);copy=c;wrap_start(nullptr,&c,nullptr);assert(!memcmp(&c,&copy,sizeof(c)));wrap_ready(nullptr,&c,nullptr);wrap_sync(nullptr,&c,nullptr);wrap_swap(nullptr,&c,nullptr);assert(calls==4);printf("mode %d actual=%d batch=%llu\n",mode,active,(unsigned long long)batch0);}
