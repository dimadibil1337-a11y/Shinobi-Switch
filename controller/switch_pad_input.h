#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
// libnx standard Npad bits. Kept independent of libnx so the mapping and
// packed snapshot are exercised on a host without a controller.
namespace nxpad36 {
constexpr uint64_t bit(unsigned n) { return uint64_t(1) << n; }
constexpr uint32_t guestBit(unsigned n) { return uint32_t(1) << n; }
constexpr uint32_t buttonMask = (1u << 18) - 1;
constexpr uint64_t connectedBit = bit(62);
constexpr unsigned a=0,b=1,x=2,y=3,lstick=4,rstick=5,l=6,r=7,zl=8,zr=9,plus=10,minus=11,left=12,up=13,right=14,down=15;
constexpr uint32_t mapButtons(uint64_t held,bool nintendo) {
    constexpr std::array<unsigned,16> physical{a,b,x,y,lstick,rstick,l,r,zl,zr,plus,minus,left,up,right,down};
    constexpr std::array<unsigned,16> guest{6,7,5,8,16,17,9,11,10,12,15,13,4,1,2,3};
    uint32_t result=0;
    for(unsigned i=0;i<physical.size();i++) {
        unsigned g=guest[i];
        if(nintendo&&(g==6||g==7))g=13-g;
        if(held&bit(physical[i]))result|=guestBit(g);
    }
    return result;
}
// 11-bit two's complement axes, adequate for the guest's 8-bit pad report.
// Native Y grows up, guest/Raylib Y grows down. All four axes and buttons
// are published atomically so a disconnected pad never leaves a held input.
constexpr int quantize(int p) {
    p=std::clamp(p,-32767,32767);
    return p>=0?(p*1023+16383)/32767:-((-p*1023+16383)/32767);
}
constexpr uint64_t pack(bool connected,uint64_t held,int lx,int ly,int rx,int ry,bool nintendo) {
    if(!connected)return 0;
    const int v[]={quantize(lx),-quantize(ly),quantize(rx),-quantize(ry)};
    uint64_t out=connectedBit|mapButtons(held,nintendo);
    for(unsigned i=0;i<4;i++)out|=(uint64_t(v[i])&2047u)<<(18+11*i);
    return out;
}
constexpr bool connected(uint64_t sample){ return (sample&connectedBit)!=0; }
constexpr uint32_t buttons(uint64_t sample){ return uint32_t(sample)&buttonMask; }
constexpr float axis(uint64_t sample,unsigned i) {
    if(!connected(sample)||i>=4)return 0.f;
    const int q=int((sample>>(18+11*i))&2047u);
    return float((q&1024)?q-2048:q)/1023.f;
}
constexpr uint64_t intervalTicks=76800; // Tegra system counter: 19.2 MHz, 4 ms
}
