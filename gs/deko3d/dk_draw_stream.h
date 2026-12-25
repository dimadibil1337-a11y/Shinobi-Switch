#pragma once
#include <cstdint>
#include <limits>

// CPU-side draw buffer lifetime: a single backing allocation can contain all
// vertex/index/uniform/push data for a logical draw, and retires only after
// the batch that records those actual GPU commands.
namespace dk {
struct DrawStreamBudget {
    uint64_t bytes = 0;
    bool valid = true;
    bool add(uint64_t n, uint32_t align, uint64_t count = 1) {
        if (!valid || !align || (align & (align-1)) || !n || !count) {
            if (!n || !count) return valid;
            return valid = false;
        }
        constexpr uint64_t max = std::numeric_limits<uint32_t>::max();
        if(n>max || bytes>max-(align-1)) return valid=false;
        uint64_t start=(bytes+align-1)&~uint64_t(align-1);
        if(start>max-n || n>max-(align-1)) return valid=false;
        const uint64_t step=(n+align-1)&~uint64_t(align-1);
        if(count-1>(max-start-n)/step) return valid=false;
        bytes=start+n+(count-1)*step; return true;
    }
};
struct DrawStreamCursor {
    uint32_t capacity=0, used=0;
    bool take(uint32_t n,uint32_t align,uint32_t& at) {
        if(!n||!align||(align&(align-1)))return false;
        uint64_t p=(uint64_t(used)+align-1)&~uint64_t(align-1);
        if(p+n>capacity)return false;
        at=uint32_t(p);used=at+n;return true;
    }
};
}
