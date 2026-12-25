#pragma once
#include <cstdint>
#include <algorithm>
// Nonblocking phase-preserving average rate gate. An early tolerance of
// ~1.39ms at 60Hz avoids discarding alternate frames due to normal jitter;
// deadlines stay phase-locked, and long stalls never produce catch-up bursts.
struct PresentPhaseGate {
    uint64_t next=0;
    bool skip(uint64_t now,uint64_t period) {
        if (!period) return false;
        if (!next || (now<next && next-now>period*2)) {next=now+period;return false;}
        if(now<next && next-now>period/12) return true;
        if(now>=next && now-next>=period*2) next=now+period;
        else next=std::max(next+period,now+period/2);
        return false;
    }
};
