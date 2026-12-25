// Sony Windows HID/WASAPI haptics are unavailable on Switch.
// libnx pad input remains active; no fabricated DualSense readings.
#include <algorithm>
#include <cstdint>
struct Ps2xDualSenseInput;
bool ps2xDualSenseRead(Ps2xDualSenseInput&){return false;}
void ps2xDualSenseShutdown(){}
void ps2xHapticPulse(float,float,float,float){}
bool ps2xHapticAudioActive(){return false;}
void ps2xHapticAudioPulse(float,float,float,float){}
void ps2xHapticAudioSweep(float,float,float,float,float,float){}
void ps2xHapticBtActive(bool){}
bool ps2xHapticBtIsActive(){return false;}
void ps2xHapticRenderStereo(float* lr,unsigned frames,double){if(lr)std::fill(lr,lr+frames*2u,0.f);}
