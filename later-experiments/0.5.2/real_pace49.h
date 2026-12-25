#pragma once
#include <cstdint>
#include <algorithm>
// Owner-thread real-frame FIFO. Never generates or repeats a picture.
struct RealPace49{
 static constexpr unsigned cap=4;
 static constexpr uint64_t period=33333333,buffer=66666666,stale=250000000,sourceTarget=66666666;
 bool lowLatency=false;
 unsigned q[cap]{},n=0;uint64_t ids[cap]{},at[cap]{},sourceAt[cap]{},next=0,lastInput=0,lastId=0,lastOut=0;
 uint64_t captured=0,presented=0,dropped=0,duplicates=0,empty=0,failed=0,maxAge=0,sourceMax=0,sourceTotal=0,sourceN=0,over50=0,over34=0,window=0;uint32_t bins[251]{};
 void reset(){dropped+=n;n=0;next=lastInput=lastId=lastOut=0;}
 bool eligible(uint64_t id)const{return id&&id!=lastId;}
 int reserve(uint64_t now,uint64_t id,uint64_t stamp=0){
  if(!stamp||stamp>now)stamp=now;
  if(!eligible(id)){++duplicates;return -1;}
  if(lastInput&&(now<lastInput||now-lastInput>stale))reset();
  if(n==cap){++dropped;for(unsigned i=1;i<n;i++)q[i-1]=q[i];--n;}
  unsigned slot=0; for(;slot<cap;slot++){bool used=false;for(unsigned i=0;i<n;i++)used|=q[i]==slot;if(!used)break;}
  if(slot==cap)return -1;
  if(!next)next=lowLatency?std::max(now,stamp+sourceTarget):now+buffer;
  else if(!n&&next+period<now){++empty;next=lowLatency?std::max(now,stamp+sourceTarget):now+buffer;}
  q[n++]=slot;ids[slot]=id;at[slot]=now;sourceAt[slot]=stamp;lastId=id;lastInput=now;++captured;return int(slot);
 }
 uint64_t deadline()const{return n?next:0;}
 int due(uint64_t now){if(!n||now<next)return -1;while(n>1&&(lowLatency ? (now>=sourceAt[q[1]]&&now-sourceAt[q[1]]>=sourceTarget) : now-at[q[0]]>buffer+period*2)){++dropped;for(unsigned i=1;i<n;i++)q[i-1]=q[i];--n;}return int(q[0]);}
 void finish(uint64_t now,bool ok,uint64_t submitted=0){if(!submitted)submitted=now;if(!n)return;if(!ok){++failed;next=now+1000000;return;}auto age=submitted-at[q[0]];maxAge=std::max(maxAge,age);const auto sourceAge=submitted>=sourceAt[q[0]]?submitted-sourceAt[q[0]]:0;sourceMax=std::max(sourceMax,sourceAge);sourceTotal+=sourceAge;++sourceN;if(lastOut&&submitted>=lastOut){auto gap=submitted-lastOut;++window;++bins[std::min<uint64_t>(250,(gap+999999)/1000000)];over34+=gap>34000000;over50+=gap>50000000;}lastOut=submitted;++presented;for(unsigned i=1;i<n;i++)q[i-1]=q[i];--n;next=std::max(next+period,now+period-1000000);}
 unsigned p95()const{uint64_t sum=0;for(unsigned i=0;i<251;i++){sum+=bins[i];if(sum>=(window*95+99)/100)return i;}return 0;}
 void clearWindow(){window=over50=over34=maxAge=sourceMax=sourceTotal=sourceN=0;for(auto& x:bins)x=0;}
};
