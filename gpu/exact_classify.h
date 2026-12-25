#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
// Normalized binary32 operands have finite magnitude <= FLT_MAX, and any
// nonzero operand >= FLT_MIN. Their product is exact in binary64, does not
// overflow/underflow binary64, and has at most 48 significant bits.
// A sum/difference can round at the binary32 classification boundaries.
// Only threshold equality can conceal a crossing; defer those to the
// original wide classifier. Zero and its sign are exact for these inputs.
namespace shinobi_exact34 {
inline constexpr double min32=static_cast<double>(std::numeric_limits<float>::min());
inline constexpr double max32=static_cast<double>(std::numeric_limits<float>::max());
struct Classification {uint8_t flags; bool rewrite; uint32_t bits;};
inline Classification classify(double result) noexcept {
    const bool neg=std::signbit(result);
    uint8_t f=neg?2u:0u;
    uint32_t b=neg?0x80000000u:0u;
    const double m=std::fabs(result);
    if(m==0.0) return {uint8_t(f|1u),true,b};
    if(m>max32) return {uint8_t(f|8u),true,b|0x7f7fffffu};
    if(m<min32) return {uint8_t(f|5u),true,b};
    return {f,false,b};
}
inline bool boundary(double result) noexcept {
    const double m=std::fabs(result);
    return m==max32 || m==min32;
}
}
