// Desktop frame interpolation disabled on a 60Hz Switch display; preserve actual guest frames.
#include "runtime/ps2_framegen.h"
namespace ps2x::framegen {
void noteFrame(const uint8_t*,uint32_t,uint32_t){}
Texture2D present(const Texture2D& frame,uint32_t,uint32_t){return frame;}
float shownPerSecond(){return 0.f;}
bool active(){return false;}
}
