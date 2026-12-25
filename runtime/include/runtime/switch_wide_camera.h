#pragma once
#include <cstdint>
#include <cstring>
namespace ps2x::switchwide {
// Exactly the native recompiled AdjustDisplayGameAspect entry writes, except
// the requested horizontal projection scale. GPR2's upper 64 bits are kept by caller.
constexpr uint32_t kAdjustDisplayGameAspect=0x234A50u;
constexpr uint32_t kSetAspect=0x332120u;
constexpr uint32_t kVerticalBits=0x3f733333u;
constexpr float kWideFactor=0.75f;
template<class Context,class SetGprLow> inline void prepare(Context& ctx,float factor,SetGprLow&& setGprLow) {
    ctx.f[12]=factor;
    const uint32_t bits=kVerticalBits;
    std::memcpy(&ctx.f[13],&bits,sizeof(bits));
    setGprLow(ctx,2u,uint64_t(bits));
    ctx.pc=kSetAspect;
}
inline bool request16x9(const char* value){return value&&std::strcmp(value,"16:9")==0;}
inline bool selectedForScene(bool armed,bool sawCamera,bool wideCamera,bool pillarbox){return armed&&sawCamera&&wideCamera&&!pillarbox;}
}
