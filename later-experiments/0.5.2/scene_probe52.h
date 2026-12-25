#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
struct SceneProbe52 {
 static constexpr unsigned w=64,h=48,n=w*h;
 std::array<uint8_t,n*3> last{};
 uint64_t count=0,exact=0,meaningful=0,black=0,skipped=0,lastMeaningTime=0,maxMeaningGap=0;
 bool initialized=false;
 void sample(const uint8_t* src,unsigned pitch,uint64_t time) {
  unsigned changed=0,active=0;bool any=false;
  for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
   auto* p=src+y*pitch+x*4;unsigned k=(y*w+x)*3;
   unsigned delta=0;for(unsigned c=0;c<3;c++){uint8_t v=p[c];delta+=std::abs(int(v)-int(last[k+c]));last[k+c]=v;}
   any|=delta!=0;changed+=delta>=12;active+=unsigned(p[0])+p[1]+p[2]>24;
  }
  ++count;black+=active<n/100;
  if(!initialized||any)++exact;
  if(!initialized||changed>=n/100){++meaningful;if(lastMeaningTime&&time>=lastMeaningTime){auto d=time-lastMeaningTime;if(d>maxMeaningGap)maxMeaningGap=d;}lastMeaningTime=time;}
  initialized=true;
 }
};
