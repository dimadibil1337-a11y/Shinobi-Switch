#include "real_pace49.h"
#include "scene_probe52.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
int main(){
 for(unsigned mode=0;mode<2;mode++)for(unsigned shape=0;shape<4;shape++){
  RealPace49 q;q.lowLatency=mode;
  std::mt19937 rng(12345);uint64_t start=1000000000,source=start,arrival=source+20000000,last=0;
  unsigned id=0;uint64_t sampleN=0,sourceDelay=0,sourceMax=0;
  for(unsigned t=0;t<180000;t++){
   uint64_t now=start+uint64_t(t)*1000000;
   while(arrival<=now){
    auto slot=q.reserve(now,++id,source);assert(slot>=0);
    assert(q.reserve(now,id,source)==-1);
    source+=shape==3?40000000:33333333;
    const uint64_t jitter=shape==0?20000000:shape==1?(id%3)*25000000:shape==2?5000000+(rng()%90000000):15000000;
    arrival=std::max(arrival,source+jitter);
   }
   int slot=q.due(now);
   if(slot>=0){bool ok=(rng()%1000)!=0;if(ok){assert(q.ids[slot]>last);last=q.ids[slot];sourceDelay+=now-q.sourceAt[slot];sourceMax=std::max(sourceMax,now-q.sourceAt[slot]);sampleN++;}
    q.finish(now,ok,now+200000);}
   assert(q.captured==q.presented+q.dropped+q.n);assert(q.n<=q.cap);
  }
  printf("mode=%u shape=%u in=%llu out=%llu drops=%llu p95=%u avg_source_ms=%.2f max_source_ms=%.2f\n",mode,shape,(unsigned long long)q.captured,(unsigned long long)q.presented,(unsigned long long)q.dropped,q.p95(),double(sourceDelay)/sampleN/1e6,double(sourceMax)/1e6);
  assert(q.presented>4000);
 }
 SceneProbe52 s;std::vector<uint8_t> rgb(SceneProbe52::w*4*SceneProbe52::h);
 s.sample(rgb.data(),SceneProbe52::w*4,1);s.sample(rgb.data(),SceneProbe52::w*4,2);assert(s.count==2&&s.exact==1&&s.meaningful==1&&s.black==2);
 rgb[0]=255;s.sample(rgb.data(),SceneProbe52::w*4,3);assert(s.exact==2&&s.meaningful==1);
 for(unsigned i=0;i<rgb.size();i+=4)rgb[i]=128;s.sample(rgb.data(),SceneProbe52::w*4,4);assert(s.exact==3&&s.meaningful==2&&s.black==3);
 puts("source timeline and sampled RGB distinction OK");
}
