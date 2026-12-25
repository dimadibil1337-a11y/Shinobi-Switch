#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <sys/stat.h>
namespace switch_perf {
inline bool enabled() {
#if defined(PLATFORM_SWITCH)
 static const bool on=[](){struct stat st{};return stat("sdmc:/switch/Shinobi/gs-profile",&st)==0;}();
 return on;
#else
 return false;
#endif
}
inline uint64_t nowNs() {
 return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
enum Stage { EE=0, VIF=1, PRODUCER=2 };
inline std::atomic<uint64_t> arrivals[3][5]{};
inline std::atomic<uint64_t> lateCount{},lateSum{},lateMax{},markerCount{},markerSum{},markerMax{};
inline void maxAtomic(std::atomic<uint64_t>& v,uint64_t n) {
 uint64_t prev=v.load(std::memory_order_relaxed);
 while(n>prev&&!v.compare_exchange_weak(prev,n,std::memory_order_relaxed)) {}
}
inline void arrival(Stage stage,uint64_t now) {
 static thread_local uint64_t prev[3]{};
 auto& last=prev[stage];
 if(last && now>=last){
  uint64_t d=now-last;
  ++arrivals[stage][d<1000000?0:d<8000000?1:d<16000000?2:d<25000000?3:4];
 }
 last=now;
}
inline void noteVblank(uint64_t now,uint64_t late) {
 arrival(EE,now);
 lateCount.fetch_add(1,std::memory_order_relaxed);
 lateSum.fetch_add(late,std::memory_order_relaxed);maxAtomic(lateMax,late);
}
inline void noteMarker(uint64_t queued) {
 const uint64_t now=nowNs(),delay=now>=queued?now-queued:0;
 arrival(VIF,now);markerCount.fetch_add(1,std::memory_order_relaxed);
 markerSum.fetch_add(delay,std::memory_order_relaxed);maxAtomic(markerMax,delay);
}
struct Snapshot {
 uint64_t hist[3][5]{},lateN=0,lateTotal=0,latePeak=0,markerN=0,markerTotal=0,markerPeak=0;
};
inline Snapshot take() {
 Snapshot s;
 for(int i=0;i<3;i++)for(int j=0;j<5;j++)s.hist[i][j]=arrivals[i][j].exchange(0,std::memory_order_relaxed);
 s.lateN=lateCount.exchange(0,std::memory_order_relaxed);s.lateTotal=lateSum.exchange(0,std::memory_order_relaxed);s.latePeak=lateMax.exchange(0,std::memory_order_relaxed);
 s.markerN=markerCount.exchange(0,std::memory_order_relaxed);s.markerTotal=markerSum.exchange(0,std::memory_order_relaxed);s.markerPeak=markerMax.exchange(0,std::memory_order_relaxed);
 return s;
}
}
