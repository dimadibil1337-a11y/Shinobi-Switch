#pragma once
#include <cstdint>
namespace VKFGLiveness {
using U=std::uint64_t;
constexpr U period=16666667,watchdog=100000000;
struct PresentLease {
 U next=0;
 bool allow(U now){if(now<next)return false;next=now+period;return true;}
};
enum class Capture {None,Normal,Rebase};
inline bool sourceChanged(bool targetWritten,bool targetChanged,bool swapChanged){return targetWritten||targetChanged||swapChanged;}
inline Capture decide(U now,U lastWall,U stamp,U lastStamp,bool history,bool changed,bool layoutChanged){
 if(!history||layoutChanged)return Capture::Rebase;
 if((lastWall&&now>=lastWall&&now-lastWall>=watchdog)||(stamp>lastStamp&&stamp-lastStamp>=watchdog))return Capture::Rebase;
 return changed?Capture::Normal:Capture::None;
}
}
