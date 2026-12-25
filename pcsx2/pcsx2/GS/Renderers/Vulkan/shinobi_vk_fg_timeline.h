#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
struct VKFGTimeline {
 using U=uint64_t; static constexpr U period=16666667,delay=3*period,maxGap=100000000,snap=4000000; static constexpr int cap=6;
 enum Kind {None,Real,Warp,Repeat}; struct Frame{U stamp=0,id=0;int slot=-1;bool used=false;};
 struct Decision{Kind kind=None;int a=-1,b=-1;float alpha=0;U stamp=0,id=0;};
 std::array<Frame,cap> q{}; int n=0; U next=0,lastOutput=0,lastOutputId=0,lastCapture=0,lastCaptureId=0,origin=0,lastRealId=0;
 U real=0,warp=0,repeat=0,dropped=0,duplicate=0,late=0,missed=0,evicted=0;
 U target(U now)const{U t=now>=delay?now-delay:0;if(origin && t>=origin)t=origin+((t-origin)/period)*period;return std::max(lastOutput,t);}
 void eraseFirst(){if(!q[0].used)++dropped;for(int i=1;i<n;i++)q[i-1]=q[i];--n;}
 void prune(U t){while(n>1&&q[1].stamp<=t)eraseFirst();}
 int capture(U stamp,U id,U now){
  if(id && id==lastCaptureId){++duplicate;return -1;}
  if(!stamp||!id||stamp>now||stamp<=lastCapture||id<lastCaptureId||stamp<lastOutput){++late;return -1;}
  prune(target(now));if(n==cap){eraseFirst();++evicted;}
  unsigned used=0;for(int i=0;i<n;i++)used|=1u<<q[i].slot;
  int slot=0;while(used&(1u<<slot))++slot;
  q[n++]={stamp,id,slot,false};if(!origin)origin=stamp;lastCapture=stamp;lastCaptureId=id;return slot;
 }
 Decision endpoint(const Frame& f)const{return {f.stamp==lastOutput&&f.id==lastOutputId?Repeat:Real,f.slot,f.slot,0,f.stamp,f.id};}
 Decision pump(U now){
  if(!n||(next&&now<next))return {};
  if(next&&now>next)missed+=(now-next)/period;
  next=now+period; U t=target(now);prune(t);
  if(t && t==lastOutput && lastOutputId==0)return {Repeat,-1,-1,0,t,0};
  int j=0;while(j<n&&q[j].stamp<t)++j;
  if(j==0)return endpoint(q[0]);if(j==n)return endpoint(q[n-1]);
  const Frame &a=q[j-1],&b=q[j];const U gap=b.stamp-a.stamp;
  if(a.id>lastRealId&&a.stamp>=lastOutput)return endpoint(a);
  if(t-a.stamp<=snap&&a.stamp>=lastOutput)return endpoint(a);
  if(b.stamp-t<=snap)return endpoint(b);
  if(gap>maxGap)return t-a.stamp<b.stamp-t&&a.stamp>=lastOutput?endpoint(a):endpoint(b);
  return {Warp,a.slot,b.slot,float(double(t-a.stamp)/double(gap)),t,0};
 }
 void finish(const Decision& d,bool ok){if(!ok||d.kind==None)return;for(int i=0;i<n;i++)if(q[i].slot==d.a||q[i].slot==d.b)q[i].used=true;lastOutput=d.stamp;lastOutputId=d.id;if(d.kind==Real){++real;lastRealId=std::max(lastRealId,d.id);}else if(d.kind==Warp)++warp;else ++repeat;}
};
