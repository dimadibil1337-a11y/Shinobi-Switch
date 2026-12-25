#include "switch_pad_input.h"
#include "launcher.cpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
int main(){
 using namespace nxpad36;
 const unsigned expected[]={6,7,5,8,16,17,9,11,10,12,15,13,4,1,2,3};
 unsigned long checks=0;
 for(unsigned held=0;held<65536;held++){
  uint32_t mask=0; for(unsigned i=0;i<16;++i)if(held&(1u<<i))mask|=guestBit(expected[i]);
  assert(mapButtons(held,false)==mask);
  uint32_t swapped=(mask&~(guestBit(6)|guestBit(7)))|((mask&guestBit(6))<<1)|((mask&guestBit(7))>>1);
  assert(mapButtons(held,true)==swapped);
  auto s=pack(true,held,0,0,0,0,false);assert(connected(s));assert(buttons(s)==mask);
  assert(pack(false,held,32767,32767,-32768,-32768,true)==0);checks+=5;
 }
 for(int v=-32768;v<=32767;++v){
   auto s=pack(true,65535,v,v,v,v,false);
   float truth=std::clamp(v/32767.f,-1.f,1.f);
   assert(std::abs(axis(s,0)-truth)<0.0005f);assert(std::abs(axis(s,1)+truth)<0.0005f);
   assert(axis(s,0)==axis(s,2)&&axis(s,1)==axis(s,3));
   assert(axis(0,0)==0.f&&axis(s,4)==0.f);checks+=5;
 }
 using namespace shinobi_launcher;
 Config c;change(c,5,1);assert(c.pad==1);change(c,5,1);assert(c.pad==0);
 char v[]="pad_layout=nintendo";parse(c,v);assert(c.pad==1);
 assert(save("/tmp/shinobi-36-test.ini",c));auto back=load("/tmp/shinobi-36-test.ini");assert(back.pad==1);std::remove("/tmp/shinobi-36-test.ini");
 std::vector<uint32_t> px(W*H+2,0xdeadbeef);for(int row=0;row<6;row++){draw({px.data()+1,W},c,row,true,false,false);assert(px.front()==0xdeadbeef&&px.back()==0xdeadbeef);}
 std::cout<<"Input mapping, stick axes, disconnect and launcher: "<<checks+12<<" checks passed\n";
}
