#pragma once
#include "gpu35_cache.h"
namespace ps2x::vu1c {
// This hook is used only inside FAST0400, which already proves no budget
// exit and no tracking. The four FMACs keep the same matrix and vertex
// registers; the intervening VF25 multiply and DIV do not alter them.
inline thread_local bool gpu35offered=false;
inline bool gpu35lookupFast(Exec&x,vu35::Result&r){if(g_vu1FastMode||floatBits(x.vf[0][3])!=0x3f800000u)return false;vu35::Job job{};memcpy(job.col,&x.vf[28],64);memcpy(job.vertex,x.vf[20],12);job.vertex[3]=0x3f800000u;if(vu35::lookup(job,r))return true;if(!gpu35offered&&x.memSize==16384u){gpu35offered=true;vu35::offer(&x.vf[28],x.mem,x.top);}return false;}
PS2X_VU1C_INLINE __m128 gpu35consume(const vu35::Stage&s,__m128i& sign,__m128i& mag){sign=_mm_or_si128(sign,_mm_loadu_si128(reinterpret_cast<const __m128i*>(s.sign)));mag=_mm_min_epu32(mag,_mm_loadu_si128(reinterpret_cast<const __m128i*>(s.minimum)));return _mm_loadu_ps(reinterpret_cast<const float*>(s.value));}
}
