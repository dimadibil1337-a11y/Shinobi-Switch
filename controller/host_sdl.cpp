// Host bridge for the real PS2 runtime: present guest RGBA framebuffer, physical
// Switch controls and SPU2/legacy PCM audio. No PS2 GPU behavior is replaced.
#include "raylib.h"
#include "runtime/switch_diagnostics.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef __SWITCH__
#include <switch.h>
#include "switch_pad_input.h"
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <mutex>
#include <limits>
#include <unordered_map>
#include <vector>

namespace {
SDL_Window *window=nullptr;
SDL_Renderer *renderer=nullptr;
SDL_GameController *controller=nullptr;
std::unordered_map<unsigned,SDL_Texture*> textures;
unsigned nextTexture=1, configFlags=0;
int targetFps=60, exitKey=256;
std::atomic<float> masterVolume{1.f};
std::atomic<uint32_t> previousButtons{0};
std::array<std::atomic_bool,512> pressedKeys{};
size_t nextPressedKey=0;
SDL_BlendMode textureBlend=SDL_BLENDMODE_NONE;
SDL_Texture* previousRenderTarget=nullptr;
std::atomic_bool quitting{false}, padConnected{false};
std::atomic<uint32_t> buttons{0};
std::array<std::atomic<float>,4> axes{};
std::array<std::atomic_bool,512> keys{};
auto start=std::chrono::steady_clock::now(), frameEnd=start;
int displayRefresh=60;
bool presentVsync=false, inputOnly=false;
#ifdef __SWITCH__
static_assert(HidNpadButton_A==nxpad36::bit(nxpad36::a));
static_assert(HidNpadButton_B==nxpad36::bit(nxpad36::b));
static_assert(HidNpadButton_X==nxpad36::bit(nxpad36::x));
static_assert(HidNpadButton_Y==nxpad36::bit(nxpad36::y));
static_assert(HidNpadButton_StickL==nxpad36::bit(nxpad36::lstick));
static_assert(HidNpadButton_StickR==nxpad36::bit(nxpad36::rstick));
static_assert(HidNpadButton_L==nxpad36::bit(nxpad36::l));
static_assert(HidNpadButton_R==nxpad36::bit(nxpad36::r));
static_assert(HidNpadButton_ZL==nxpad36::bit(nxpad36::zl));
static_assert(HidNpadButton_ZR==nxpad36::bit(nxpad36::zr));
static_assert(HidNpadButton_Plus==nxpad36::bit(nxpad36::plus));
static_assert(HidNpadButton_Minus==nxpad36::bit(nxpad36::minus));
static_assert(HidNpadButton_Left==nxpad36::bit(nxpad36::left));
static_assert(HidNpadButton_Up==nxpad36::bit(nxpad36::up));
static_assert(HidNpadButton_Right==nxpad36::bit(nxpad36::right));
static_assert(HidNpadButton_Down==nxpad36::bit(nxpad36::down));
PadState pad{};
std::atomic_bool padInitialized{false};
std::atomic<uint64_t> nativeSnapshot{0}, nextPadTick{0};
std::atomic_flag padReadLock=ATOMIC_FLAG_INIT;
bool nintendoLayout=false;
uint32_t uiPadButtons=0;
// A consumer can sample without waiting for GS presentation, but only one
// thread touches PadState. No SDL calls off the window owner.
void refreshNativePad(){
    if(!padInitialized.load(std::memory_order_acquire))return;
    const uint64_t now=armGetSystemTick();
    if(now<nextPadTick.load(std::memory_order_relaxed))return;
    if(padReadLock.test_and_set(std::memory_order_acquire))return;
    if(padInitialized.load(std::memory_order_relaxed)&&now>=nextPadTick.load(std::memory_order_relaxed)){
        padUpdate(&pad);
        const auto ls=padGetStickPos(&pad,0),rs=padGetStickPos(&pad,1);
        nativeSnapshot.store(nxpad36::pack(padIsConnected(&pad),padGetButtons(&pad),ls.x,ls.y,rs.x,rs.y,nintendoLayout),std::memory_order_release);
        nextPadTick.store(now+nxpad36::intervalTicks,std::memory_order_relaxed);
    }
    padReadLock.clear(std::memory_order_release);
}
uint64_t readNativePad(){
    refreshNativePad();
    return nativeSnapshot.load(std::memory_order_acquire);
}
#endif
void logError(const char *action){ std::fprintf(stderr,"[switch-host] %s: %s\n",action,SDL_GetError()); }
SDL_Texture* obj(Texture2D t) {
    auto it=textures.find(t.id); return it==textures.end()?nullptr:it->second;
}
bool validImage(int w,int h) { return w>0 && h>0 && w<=8192 && h<=8192; }
uint32_t bit(int i){return i>0&&i<32?1u<<i:0;}
void pollInput(){
    SDL_Event e;
    while(SDL_PollEvent(&e)) {
        if(e.type==SDL_QUIT || e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE) quitting=true;
#ifndef __SWITCH__
        if(e.type==SDL_CONTROLLERDEVICEADDED && !controller && SDL_IsGameController(e.cdevice.which))
            controller=SDL_GameControllerOpen(e.cdevice.which);
        if(e.type==SDL_CONTROLLERDEVICEREMOVED && controller && !SDL_GameControllerGetAttached(controller)){
            SDL_GameControllerClose(controller); controller=nullptr;
        }
#endif
    }
    uint32_t mask=0;
#ifdef __SWITCH__
    const auto sample=readNativePad();
    mask=nxpad36::buttons(sample);
    previousButtons.store(uiPadButtons,std::memory_order_release);
    uiPadButtons=mask;
#else
    if(controller && SDL_GameControllerGetAttached(controller)){
        padConnected.store(true,std::memory_order_release);
        struct Mapping{int guest; SDL_GameControllerButton host;};
        const Mapping map[]={{1,SDL_CONTROLLER_BUTTON_DPAD_UP},{2,SDL_CONTROLLER_BUTTON_DPAD_RIGHT},{3,SDL_CONTROLLER_BUTTON_DPAD_DOWN},{4,SDL_CONTROLLER_BUTTON_DPAD_LEFT},
        {5,SDL_CONTROLLER_BUTTON_Y},{6,SDL_CONTROLLER_BUTTON_B},{7,SDL_CONTROLLER_BUTTON_A},{8,SDL_CONTROLLER_BUTTON_X},
        {9,SDL_CONTROLLER_BUTTON_LEFTSHOULDER},{11,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
        {13,SDL_CONTROLLER_BUTTON_BACK},{15,SDL_CONTROLLER_BUTTON_START},{16,SDL_CONTROLLER_BUTTON_LEFTSTICK},{17,SDL_CONTROLLER_BUTTON_RIGHTSTICK}};
        for(const auto &m:map) if(SDL_GameControllerGetButton(controller,m.host)) mask|=bit(m.guest);
        if(SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16384)mask|=bit(10);
        if(SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16384)mask|=bit(12);
        for(int i=0;i<4;++i) axes[i].store(std::clamp(SDL_GameControllerGetAxis(controller,static_cast<SDL_GameControllerAxis>(i))/32767.f,-1.f,1.f),std::memory_order_relaxed);
    }else padConnected.store(false,std::memory_order_release);
#endif
#ifndef __SWITCH__
    previousButtons.store(buttons.exchange(mask,std::memory_order_acq_rel),std::memory_order_release);
#endif
    const auto state=SDL_GetKeyboardState(nullptr);
    auto setKey=[&](int k,int sc){const bool now=state[sc]!=0; const bool was=keys[k].exchange(now,std::memory_order_relaxed);pressedKeys[k].store(now&&!was,std::memory_order_relaxed);};
    for(int c=65;c<=90;++c)setKey(c,SDL_SCANCODE_A+c-65);
    for(int c=KEY_F1;c<=KEY_F12;++c)setKey(c,SDL_SCANCODE_F1+c-KEY_F1);
    const std::pair<int,SDL_Scancode> map[]={{KEY_SPACE,SDL_SCANCODE_SPACE},{KEY_ZERO,SDL_SCANCODE_0},{KEY_ONE,SDL_SCANCODE_1},{KEY_THREE,SDL_SCANCODE_3},
      {KEY_ESCAPE,SDL_SCANCODE_ESCAPE},{KEY_ENTER,SDL_SCANCODE_RETURN},{KEY_TAB,SDL_SCANCODE_TAB},{KEY_RIGHT,SDL_SCANCODE_RIGHT},
      {KEY_LEFT,SDL_SCANCODE_LEFT},{KEY_DOWN,SDL_SCANCODE_DOWN},{KEY_UP,SDL_SCANCODE_UP},{KEY_LEFT_SHIFT,SDL_SCANCODE_LSHIFT},
      {KEY_RIGHT_SHIFT,SDL_SCANCODE_RSHIFT},{KEY_LEFT_CONTROL,SDL_SCANCODE_LCTRL},{KEY_RIGHT_CONTROL,SDL_SCANCODE_RCTRL},
      {KEY_LEFT_ALT,SDL_SCANCODE_LALT},{KEY_RIGHT_ALT,SDL_SCANCODE_RALT},{KEY_BACKSPACE,SDL_SCANCODE_BACKSPACE},
      {KEY_INSERT,SDL_SCANCODE_INSERT},{KEY_DELETE,SDL_SCANCODE_DELETE},{KEY_PAGE_UP,SDL_SCANCODE_PAGEUP},{KEY_PAGE_DOWN,SDL_SCANCODE_PAGEDOWN},
      {KEY_HOME,SDL_SCANCODE_HOME},{KEY_END,SDL_SCANCODE_END},{KEY_KP_0,SDL_SCANCODE_KP_0},{KEY_KP_1,SDL_SCANCODE_KP_1},
      {KEY_KP_2,SDL_SCANCODE_KP_2},{KEY_KP_3,SDL_SCANCODE_KP_3},{KEY_KP_4,SDL_SCANCODE_KP_4},{KEY_KP_5,SDL_SCANCODE_KP_5},
      {KEY_KP_6,SDL_SCANCODE_KP_6},{KEY_KP_7,SDL_SCANCODE_KP_7},{KEY_KP_8,SDL_SCANCODE_KP_8},{KEY_KP_9,SDL_SCANCODE_KP_9},
      {KEY_KP_DECIMAL,SDL_SCANCODE_KP_PERIOD},{KEY_KP_ADD,SDL_SCANCODE_KP_PLUS},{KEY_KP_SUBTRACT,SDL_SCANCODE_KP_MINUS},{KEY_KP_ENTER,SDL_SCANCODE_KP_ENTER},{KEY_KP_EQUAL,SDL_SCANCODE_KP_EQUALS},
      {KEY_APOSTROPHE,SDL_SCANCODE_APOSTROPHE},{KEY_COMMA,SDL_SCANCODE_COMMA},{KEY_MINUS,SDL_SCANCODE_MINUS},{KEY_PERIOD,SDL_SCANCODE_PERIOD},
      {KEY_SLASH,SDL_SCANCODE_SLASH},{KEY_SEMICOLON,SDL_SCANCODE_SEMICOLON},{KEY_EQUAL,SDL_SCANCODE_EQUALS},{KEY_LEFT_BRACKET,SDL_SCANCODE_LEFTBRACKET},
      {KEY_BACKSLASH,SDL_SCANCODE_BACKSLASH},{KEY_RIGHT_BRACKET,SDL_SCANCODE_RIGHTBRACKET},{KEY_GRAVE,SDL_SCANCODE_GRAVE}};
    for(auto m:map)setKey(m.first,m.second);
    nextPressedKey=0;
    if(exitKey>0&&exitKey<static_cast<int>(keys.size())&&keys[exitKey].load())quitting=true;
}

struct StreamState { AudioCallback callback=nullptr; bool playing=false; };
struct SampleState {
    std::vector<int16_t> pcm;
    unsigned rate=48000,channels=1;
    double pos=0; float pitch=1.f,vol=1.f; bool playing=false;
};
SDL_AudioDeviceID device=0;
std::vector<StreamState*> streams;
std::vector<SampleState*> sounds;
// Device lock protects callback-visible stream/sample state. Close joins callback.
#ifdef __SWITCH__
std::mutex nativeAudioMutex;
bool nativeAudio=false; // set by owner before worker start; cleared only after joining
std::atomic_bool nativeAudioReady{false}, nativeAudioStop{false};
std::atomic<uint32_t> nativeAudioFault{0};
Thread nativeAudioThread{};
constexpr unsigned NativeFrames=512, NativeBuffers=3;
constexpr size_t NativeDataBytes=NativeFrames*2*sizeof(int16_t);
alignas(0x1000) std::array<std::array<uint8_t,0x1000>,NativeBuffers> nativeStorage{};
std::array<AudioOutBuffer,NativeBuffers> nativeBuffers{};
#endif
struct AudioLock {
    SDL_AudioDeviceID id;
    AudioLock():id(device){
#ifdef __SWITCH__
        if(nativeAudio){nativeAudioMutex.lock();return;}
#endif
        if(id)SDL_LockAudioDevice(id);
    }
    ~AudioLock(){
#ifdef __SWITCH__
        if(nativeAudio){nativeAudioMutex.unlock();return;}
#endif
        if(id)SDL_UnlockAudioDevice(id);
    }
};
// Callback thread writes only atomics; no file I/O, allocation or waits.
std::atomic<uint64_t> audioCallbacks{0}, audioRequested{0}, audioNoStream{0};
std::atomic<uint64_t> audioMaxGapUs{0}, audioMaxWorkUs{0}, audioLateCallbacks{0};
uint64_t lastCallbackUs=0; // callback thread only (reset before opening a device)
uint64_t timeUs(){return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());}
void maxMetric(std::atomic<uint64_t>& metric,uint64_t value){
    auto old=metric.load(std::memory_order_relaxed);
    while(old<value&&!metric.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
}
void mixAudio(void*,Uint8 *data,int len) {
    const uint64_t entry=timeUs();
    std::memset(data,0,static_cast<size_t>(len));
    const unsigned frames=static_cast<unsigned>(len)/(sizeof(int16_t)*2);
    auto *out=reinterpret_cast<int16_t*>(data);
    // Runtime only loads one SPU2 callback; use first active callback, then mix samples.
    audioCallbacks.fetch_add(1,std::memory_order_relaxed);
    audioRequested.fetch_add(frames,std::memory_order_relaxed);
    if(lastCallbackUs){
        const uint64_t gap=entry-lastCallbackUs;
        maxMetric(audioMaxGapUs,gap);
        if(gap>frames*1000000ull/48000*2)audioLateCallbacks.fetch_add(1,std::memory_order_relaxed);
    }
    lastCallbackUs=entry;
    bool active=false;
    for(auto *st:streams)if(st->playing&&st->callback){st->callback(data,frames);active=true;break;}
    if(!active)audioNoStream.fetch_add(frames,std::memory_order_relaxed);
    for(auto *s:sounds) if(s->playing) {
        for(unsigned f=0;f<frames;++f){
            size_t p=static_cast<size_t>(s->pos);
            if(p>=s->pcm.size()/s->channels){s->playing=false;break;}
            for(unsigned ch=0;ch<2;++ch){
                const int in=s->pcm[p*s->channels+std::min(ch,s->channels-1)];
                const int sample=out[f*2+ch]+static_cast<int>(in*s->vol);
                out[f*2+ch]=static_cast<int16_t>(std::clamp(sample,-32768,32767));
            }
            s->pos+=static_cast<double>(s->rate)*s->pitch/48000.;
        }
    }
    const float gain=masterVolume.load(std::memory_order_relaxed);
    if(gain!=1.f)for(unsigned i=0;i<frames*2u;++i)out[i]=static_cast<int16_t>(out[i]*gain);
    maxMetric(audioMaxWorkUs,timeUs()-entry);
}
#ifdef __SWITCH__
void runNativeAudio(void*){
    // One worker owns all append/wait calls; the main thread stops the service
    // only after the worker exits. Multiple queued buffers keep real 48 kHz
    // playback continuous across IPC / scheduler wakeup jitter.
    while(!nativeAudioStop.load(std::memory_order_acquire)){
        AudioOutBuffer *released=nullptr;
        u32 count=0;
        const Result rc=audoutWaitPlayFinish(&released,&count,100000000ULL);
        if(nativeAudioStop.load(std::memory_order_acquire))break;
        if(rc==KERNELRESULT(TimedOut))continue;
        if(R_FAILED(rc)){
            nativeAudioFault.store(rc,std::memory_order_release);
            break;
        }
        if(!count)continue;
        if(count!=1 || std::none_of(nativeBuffers.begin(),nativeBuffers.end(),
                [released](const auto& b){return &b==released;})){
            nativeAudioFault.store(0xffffffffu,std::memory_order_release);break;
        }
        {
            std::lock_guard<std::mutex> lock(nativeAudioMutex);
            mixAudio(nullptr,static_cast<Uint8*>(released->buffer),static_cast<int>(NativeDataBytes));
        }
        armDCacheFlush(released->buffer,NativeDataBytes);
        const Result append=audoutAppendAudioOutBuffer(released);
        if(R_FAILED(append)){
            nativeAudioFault.store(append,std::memory_order_release);break;
        }
    }
    nativeAudioReady.store(false,std::memory_order_release);
}
bool startNativeAudio(){
    Result rc=audoutInitialize();
    if(R_FAILED(rc)){switch_diag::event("[audio] native audout init failed rc=%x",rc);return false;}
    bool threadCreated=false;
    bool started=false;
    auto fail=[&](const char *stage, Result result){
        switch_diag::event("[audio] native audout %s failed rc=%x; SDL fallback",stage,result);
        if(threadCreated)threadClose(&nativeAudioThread);
        if(started)audoutStopAudioOut();
        audoutExit();
        nativeAudio=false;nativeAudioReady=false;
        return false;
    };
    if(audoutGetSampleRate()!=48000||audoutGetChannelCount()!=2||audoutGetPcmFormat()!=PcmFormat_Int16)
        return fail("format",0xffffffffu);
    nativeAudioStop=false;nativeAudioFault=0;
    lastCallbackUs=0;
    for(unsigned i=0;i<NativeBuffers;++i){
        auto& storage=nativeStorage[i];storage.fill(0);
        auto& b=nativeBuffers[i];b={};
        b.buffer=storage.data();b.buffer_size=storage.size();b.data_size=NativeDataBytes;
        armDCacheFlush(b.buffer,b.data_size);
        rc=audoutAppendAudioOutBuffer(&b);
        if(R_FAILED(rc))return fail("prime",rc);
    }
    rc=audoutStartAudioOut();
    if(R_FAILED(rc))return fail("start",rc);
    started=true;
    rc=threadCreate(&nativeAudioThread,runNativeAudio,nullptr,nullptr,0x10000,0x2b,-2);
    if(R_FAILED(rc))return fail("threadCreate",rc);
    threadCreated=true;
    nativeAudio=true;nativeAudioReady=true;
    rc=threadStart(&nativeAudioThread);
    if(R_FAILED(rc))return fail("threadStart",rc);
    switch_diag::event("native audio opened driver=audout rate=48000 channels=2 frameblock=%u queue=%u",NativeFrames,NativeBuffers);
    return true;
}
void closeNativeAudio(){
    nativeAudioStop.store(true,std::memory_order_release);
    threadWaitForExit(&nativeAudioThread);
    threadClose(&nativeAudioThread);
    audoutStopAudioOut();
    audoutExit();
    nativeAudio=false;nativeAudioReady=false;
}
#endif
StreamState *asStream(AudioStream a){return static_cast<StreamState*>(a.buffer);}
SampleState *asSound(Sound s){return static_cast<SampleState*>(s.stream.buffer);}
}
void SetConfigFlags(unsigned flags){configFlags=flags;}
void InitWindow(int width,int height,const char *title) {
    SDL_SetMainReady();
    quitting=false;
#if defined(PS2X_HAVE_SWITCH_PCSX2_GS)
    const char *kind=std::getenv("PS2X_RENDERER");
    inputOnly=kind&&std::strcmp(kind,"pcsx2")==0;
#endif
    if(SDL_InitSubSystem(inputOnly ? SDL_INIT_TIMER|SDL_INIT_EVENTS : SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)!=0){logError("SDL init");quitting=true;return;}
#ifdef __SWITCH__
    padConfigureInput(1,HidNpadStyleSet_NpadFullCtrl);
    padInitializeDefault(&pad);
    const char* layout=std::getenv("PS2X_SWITCH_PAD_LAYOUT");
    nintendoLayout=layout&&std::strcmp(layout,"nintendo")==0;
    nextPadTick.store(0,std::memory_order_relaxed);
    nativeSnapshot.store(0,std::memory_order_relaxed);
    uiPadButtons=0;previousButtons.store(0,std::memory_order_relaxed);
    padInitialized.store(true,std::memory_order_release);
    switch_diag::event("[input36] native Npad on-demand 4ms; layout=%s",nintendoLayout?"nintendo":"ps2");
    width=1280;height=720;
#endif
    if(inputOnly){
        frameEnd=std::chrono::steady_clock::now();
        switch_diag::event("[host] direct GS owns display; SDL input only");
        pollInput();
        return;
    }
    window=SDL_CreateWindow(title,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,width,height,
#ifdef __SWITCH__
        SDL_WINDOW_FULLSCREEN
#else
        (configFlags&FLAG_WINDOW_RESIZABLE)?SDL_WINDOW_RESIZABLE:0
#endif
    );
    if(!window){logError("window");quitting=true;return;}
    renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    if(!renderer)renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!renderer){logError("renderer");quitting=true;return;}
    SDL_RendererInfo info{};
    if(SDL_GetRendererInfo(renderer,&info)==0){
        presentVsync=(info.flags & SDL_RENDERER_PRESENTVSYNC)!=0u;
        switch_diag::event("SDL renderer=%s flags=0x%x vsync=%d",info.name?info.name:"?",info.flags,presentVsync);
    }
    SDL_DisplayMode mode{}; const int index=SDL_GetWindowDisplayIndex(window);
    if(index>=0&&SDL_GetCurrentDisplayMode(index,&mode)==0&&mode.refresh_rate>0)displayRefresh=mode.refresh_rate;
    frameEnd=std::chrono::steady_clock::now();
#ifndef __SWITCH__
    for(int i=0;i<SDL_NumJoysticks();++i)if(SDL_IsGameController(i)){controller=SDL_GameControllerOpen(i);if(controller)break;}
#endif
    pollInput();
}
bool IsWindowReady(){return inputOnly|| (window&&renderer);}
void CloseWindow(){
#ifdef __SWITCH__
    padInitialized.store(false,std::memory_order_release);
    while(padReadLock.test_and_set(std::memory_order_acquire))svcSleepThread(1000);
    nativeSnapshot.store(0,std::memory_order_release);
    padReadLock.clear(std::memory_order_release);
#endif
    if(controller){SDL_GameControllerClose(controller);controller=nullptr;}
    for(auto &[id,t]:textures)SDL_DestroyTexture(t); textures.clear();
    if(renderer)SDL_DestroyRenderer(renderer);renderer=nullptr;
    if(window)SDL_DestroyWindow(window);window=nullptr;
    SDL_QuitSubSystem(inputOnly ? SDL_INIT_TIMER|SDL_INIT_EVENTS : SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER);
    inputOnly=false;
}
bool WindowShouldClose(){
#ifdef __SWITCH__
    if(!appletMainLoop())quitting=true;
#endif
    return !IsWindowReady()||quitting.load();
}
void ToggleBorderlessWindowed(){if(window)SDL_SetWindowFullscreen(window,SDL_WINDOW_FULLSCREEN_DESKTOP);}
int GetScreenWidth(){if(inputOnly)return 1280;int w=0,h=0;if(renderer)SDL_GetRendererOutputSize(renderer,&w,&h);return w;}
int GetScreenHeight(){if(inputOnly)return 720;int w=0,h=0;if(renderer)SDL_GetRendererOutputSize(renderer,&w,&h);return h;}
void SetTargetFPS(int fps){targetFps=fps;}
double GetTime(){return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();}
void BeginDrawing(){}
void EndDrawing(){
    const auto beforePresent=std::chrono::steady_clock::now();
    if(renderer)SDL_RenderPresent(renderer);
    const auto afterPresent=std::chrono::steady_clock::now();
#ifdef PLATFORM_SWITCH
    static auto lastReport=afterPresent;
    static uint64_t frameCount=0, workUs=0, presentUs=0, maxWorkUs=0;
    const uint64_t work=std::chrono::duration_cast<std::chrono::microseconds>(beforePresent-frameEnd).count();
    workUs+=work;maxWorkUs=std::max(maxWorkUs,work);
    presentUs+=std::chrono::duration_cast<std::chrono::microseconds>(afterPresent-beforePresent).count();
    ++frameCount;
    if(afterPresent-lastReport>=std::chrono::seconds(5)){
        switch_diag::event("[host] polls_or_frames=%llu work_avg_us=%llu work_max_us=%llu present_avg_us=%llu audio_callbacks=%llu audio_frames=%llu audio_no_stream_frames=%llu audio_late=%llu audio_gap_max_us=%llu audio_callback_max_us=%llu",
            (unsigned long long)frameCount,(unsigned long long)(workUs/frameCount),(unsigned long long)maxWorkUs,(unsigned long long)(presentUs/frameCount),
            (unsigned long long)audioCallbacks.load(std::memory_order_relaxed),(unsigned long long)audioRequested.load(std::memory_order_relaxed),
            (unsigned long long)audioNoStream.load(std::memory_order_relaxed),(unsigned long long)audioLateCallbacks.load(std::memory_order_relaxed),
            (unsigned long long)audioMaxGapUs.exchange(0,std::memory_order_relaxed),(unsigned long long)audioMaxWorkUs.exchange(0,std::memory_order_relaxed));
#ifdef __SWITCH__
        const auto fault=nativeAudioFault.load(std::memory_order_acquire);
        static bool faultLogged=false;
        if(fault&&!faultLogged){faultLogged=true;switch_diag::event("[audio] native playback stopped rc=%x",fault);}
#endif
        lastReport=afterPresent;frameCount=workUs=presentUs=maxWorkUs=0;
    }
#endif
    pollInput();
    // Never impose a second 60 Hz sleep on a vsynced renderer. For a non-vsynced
    // renderer or a lower requested frame rate, pace the *whole* host frame,
    // including guest framebuffer extraction and texture upload before BeginDrawing.
    if(targetFps>0&&(!presentVsync||targetFps<displayRefresh)){
        const double delay=1./targetFps-std::chrono::duration<double>(std::chrono::steady_clock::now()-frameEnd).count();
        if(delay>0.001)SDL_Delay(static_cast<Uint32>(delay*1000.));
    }
    frameEnd=std::chrono::steady_clock::now();
}
void ClearBackground(Color c){if(renderer){SDL_SetRenderDrawColor(renderer,c.r,c.g,c.b,c.a);SDL_RenderClear(renderer);}}
Image GenImageColor(int w,int h,Color c){
    if(!validImage(w,h))return {};
    auto *p=static_cast<Color*>(std::malloc(static_cast<size_t>(w)*h*sizeof(Color)));
    if(!p)return {};
    std::fill_n(p,static_cast<size_t>(w)*h,c);return {p,w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}
void UnloadImage(Image i){std::free(i.data);}
bool ExportImage(Image i,const char *name){
    if(!name||!i.data||!validImage(i.width,i.height))return false;
    const size_t n=std::strlen(name);if(n<4||std::strcmp(name+n-4,".bmp")!=0)return false;
    auto *surface=SDL_CreateRGBSurfaceWithFormatFrom(i.data,i.width,i.height,32,i.width*4,SDL_PIXELFORMAT_RGBA32);
    if(!surface)return false;int status=SDL_SaveBMP(surface,name);SDL_FreeSurface(surface);return status==0;
}
Texture2D LoadTextureFromImage(Image i){
    if(!renderer||!i.data||!validImage(i.width,i.height)||i.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)return {};
    auto *t=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,i.width,i.height);
    if(!t){logError("create texture");return {};}
    if(SDL_UpdateTexture(t,nullptr,i.data,i.width*4)){logError("upload texture");SDL_DestroyTexture(t);return {};}
    SDL_SetTextureBlendMode(t,SDL_BLENDMODE_NONE);
    unsigned id=nextTexture++; if(!id) id=nextTexture++;
    textures[id]=t;
    return {id,i.width,i.height,1,i.format};
}
void UnloadTexture(Texture2D t){auto it=textures.find(t.id);if(it!=textures.end()){SDL_DestroyTexture(it->second);textures.erase(it);}}
void UpdateTexture(Texture2D t,const void *p){if(auto *s=obj(t);s&&p)if(SDL_UpdateTexture(s,nullptr,p,t.width*4))logError("update texture");}
void UpdateTextureRec(Texture2D t,Rectangle r,const void *p){
    SDL_Rect dst{static_cast<int>(r.x),static_cast<int>(r.y),static_cast<int>(r.width),static_cast<int>(r.height)};
    if(!p||dst.x<0||dst.y<0||dst.w<=0||dst.h<=0||dst.x>t.width-dst.w||dst.y>t.height-dst.h)return;
    if(auto *s=obj(t);s&&SDL_UpdateTexture(s,&dst,p,dst.w*4))logError("update texture region");
}
void SetTextureFilter(Texture2D t,int f){
#if SDL_VERSION_ATLEAST(2,0,12)
    if(auto *s=obj(t))SDL_SetTextureScaleMode(s,f==TEXTURE_FILTER_BILINEAR?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
#else
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,f==TEXTURE_FILTER_BILINEAR?"1":"0");
#endif
}
void DrawTexturePro(Texture2D t,Rectangle src,Rectangle dst,Vector2 origin,float rotation,Color tint){
    if(auto *s=obj(t);s&&renderer){
        SDL_SetTextureColorMod(s,tint.r,tint.g,tint.b);
        SDL_SetTextureAlphaMod(s,tint.a);
        if(SDL_SetTextureBlendMode(s,textureBlend)!=0)SDL_SetTextureBlendMode(s,SDL_BLENDMODE_BLEND);
        SDL_Rect sr{static_cast<int>(src.x),static_cast<int>(src.y),static_cast<int>(std::abs(src.width)),static_cast<int>(std::abs(src.height))};
        SDL_Rect dr{static_cast<int>(dst.x-origin.x),static_cast<int>(dst.y-origin.y),static_cast<int>(std::abs(dst.width)),static_cast<int>(std::abs(dst.height))};
        SDL_Point pivot{static_cast<int>(origin.x),static_cast<int>(origin.y)};
        auto flip=static_cast<SDL_RendererFlip>((src.width<0?SDL_FLIP_HORIZONTAL:0)|(src.height<0?SDL_FLIP_VERTICAL:0));
        if(rotation==0.0f&&flip==SDL_FLIP_NONE) SDL_RenderCopy(renderer,s,&sr,&dr);
        else SDL_RenderCopyEx(renderer,s,&sr,&dr,rotation,&pivot,flip);
    }
}
// Desktop interpolation shaders deliberately unsupported; constructor disabled.
Shader LoadShaderFromMemory(const char*,const char*){return {};}
int GetShaderLocation(Shader,const char*){return -1;}
void SetShaderValue(Shader,int,const void*,int){}
void SetShaderValueTexture(Shader,int,Texture2D){}
void BeginShaderMode(Shader){}
void EndShaderMode(){}
void UnloadShader(Shader){}
RenderTexture2D LoadRenderTexture(int w,int h){
    if(!renderer||!validImage(w,h))return {};
    auto *t=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,w,h);
    if(!t)return {}; unsigned id=nextTexture++;if(!id)id=nextTexture++;textures[id]=t;
    return {id,{id,w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8},{}};
}
bool IsRenderTextureValid(RenderTexture2D t){return t.id!=0;}
void UnloadRenderTexture(RenderTexture2D t){UnloadTexture(t.texture);}
void BeginTextureMode(RenderTexture2D t){if(renderer){previousRenderTarget=SDL_GetRenderTarget(renderer);SDL_SetRenderTarget(renderer,obj(t.texture));}}
void EndTextureMode(){if(renderer)SDL_SetRenderTarget(renderer,previousRenderTarget);previousRenderTarget=nullptr;}
#ifdef __SWITCH__
bool IsGamepadAvailable(int g){return g==0&&nxpad36::connected(readNativePad());}
bool IsGamepadButtonDown(int g,int b){return g==0&&(nxpad36::buttons(readNativePad())&bit(b));}
float GetGamepadAxisMovement(int g,int a){
    if(g!=0)return 0.f;
    const auto sample=readNativePad();
    if(!nxpad36::connected(sample))return 0.f;
    if(a>=0&&a<4)return nxpad36::axis(sample,unsigned(a));
    const auto held=nxpad36::buttons(sample);
    if(a==GAMEPAD_AXIS_LEFT_TRIGGER)return held&bit(GAMEPAD_BUTTON_LEFT_TRIGGER_2)?1.f:-1.f;
    if(a==GAMEPAD_AXIS_RIGHT_TRIGGER)return held&bit(GAMEPAD_BUTTON_RIGHT_TRIGGER_2)?1.f:-1.f;
    return 0.f;
}
#else
bool IsGamepadAvailable(int g){return g==0&&padConnected.load(std::memory_order_acquire);}
bool IsGamepadButtonDown(int g,int b){return IsGamepadAvailable(g)&&(buttons.load(std::memory_order_acquire)&bit(b));}
float GetGamepadAxisMovement(int g,int a){
    if(!IsGamepadAvailable(g))return 0.f;
    if(a>=0&&a<4)return axes[a].load(std::memory_order_relaxed);
    if(a==GAMEPAD_AXIS_LEFT_TRIGGER)return IsGamepadButtonDown(g,GAMEPAD_BUTTON_LEFT_TRIGGER_2)?1.f:-1.f;
    if(a==GAMEPAD_AXIS_RIGHT_TRIGGER)return IsGamepadButtonDown(g,GAMEPAD_BUTTON_RIGHT_TRIGGER_2)?1.f:-1.f;
    return 0.f;
}
#endif
bool IsKeyDown(int k){return k>=0&&k<static_cast<int>(keys.size())&&keys[k].load(std::memory_order_relaxed);}
void InitAudioDevice(){
#ifdef __SWITCH__
    if(nativeAudio||device)return;
    if(startNativeAudio())return;
#else
    if(device)return;
#endif
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)!=0){logError("audio subsystem");return;}
    SDL_AudioSpec want{};want.freq=48000;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;want.callback=mixAudio;
    lastCallbackUs=0;
    SDL_AudioSpec obtained{};
    device=SDL_OpenAudioDevice(nullptr,0,&want,&obtained,0);
    if(!device){logError("audio device");return;}
    SDL_PauseAudioDevice(device,0);
    switch_diag::event("SDL audio opened driver=%s rate=%d channels=%u buffers=%u",SDL_GetCurrentAudioDriver()?SDL_GetCurrentAudioDriver():"?",obtained.freq,obtained.channels,obtained.samples);
}
bool IsAudioDeviceReady(){
#ifdef __SWITCH__
    if(nativeAudio)return nativeAudioReady.load(std::memory_order_acquire);
#endif
    return device!=0;
}
void CloseAudioDevice(){
#ifdef __SWITCH__
    if(nativeAudio){closeNativeAudio();return;}
#endif
    if(device){SDL_CloseAudioDevice(device);device=0;}SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
AudioStream LoadAudioStream(unsigned r,unsigned b,unsigned c){
    if(!IsAudioDeviceReady()||r!=48000||b!=16||c!=2)return {};
    auto *s=new(std::nothrow) StreamState;if(!s)return {};
    AudioLock lock;streams.push_back(s);return{s,nullptr,r,b,c};
}
bool IsAudioStreamValid(AudioStream a){return a.buffer!=nullptr;}
void SetAudioStreamCallback(AudioStream a,AudioCallback cb){AudioLock lock;if(auto *s=asStream(a))s->callback=cb;}
void PlayAudioStream(AudioStream a){AudioLock lock;if(auto *s=asStream(a))s->playing=true;}
void StopAudioStream(AudioStream a){AudioLock lock;if(auto *s=asStream(a))s->playing=false;}
void UnloadAudioStream(AudioStream a){AudioLock lock;if(auto *s=asStream(a)){streams.erase(std::remove(streams.begin(),streams.end(),s),streams.end());delete s;}}
Wave LoadWaveFromMemory(const char*,const unsigned char *p,int n){
    if(!p||n<=0)return {};
    SDL_AudioSpec spec;Uint8 *data=nullptr;Uint32 size=0;
    auto *rw=SDL_RWFromConstMem(p,n);if(!rw)return {};
    if(!SDL_LoadWAV_RW(rw,1,&spec,&data,&size))return {};
    if(spec.format!=AUDIO_S16LSB||!spec.channels||spec.channels>2){SDL_FreeWAV(data);return {};}
    return {size/(2u*spec.channels),static_cast<unsigned>(spec.freq),16,spec.channels,data};
}
void UnloadWave(Wave w){if(w.data)SDL_FreeWAV(static_cast<Uint8*>(w.data));}
Sound LoadSoundFromWave(Wave w){
    if(!w.data||!w.frameCount||!w.channels||w.channels>2||w.sampleSize!=16)return {};
    auto *s=new(std::nothrow)SampleState;if(!s)return {};
    s->rate=w.sampleRate;s->channels=w.channels;const auto *p=static_cast<const int16_t*>(w.data);
    s->pcm.assign(p,p+static_cast<size_t>(w.frameCount)*w.channels);
    AudioLock lock;sounds.push_back(s);return {{s,nullptr,w.sampleRate,16,w.channels},w.frameCount};
}
void SetSoundPitch(Sound a,float pitch){AudioLock lock;if(auto*s=asSound(a))s->pitch=std::isfinite(pitch)?std::clamp(pitch,0.1f,4.f):1.f;}
void SetSoundVolume(Sound a,float vol){AudioLock lock;if(auto*s=asSound(a))s->vol=std::isfinite(vol)?std::clamp(vol,0.f,2.f):1.f;}
void PlaySound(Sound a){AudioLock lock;if(auto*s=asSound(a)){s->pos=0;s->playing=true;}}
void StopSound(Sound a){AudioLock lock;if(auto*s=asSound(a))s->playing=false;}
void UnloadSound(Sound a){AudioLock lock;if(auto*s=asSound(a)){sounds.erase(std::remove(sounds.begin(),sounds.end(),s),sounds.end());delete s;}}
bool IsSoundPlaying(Sound a){AudioLock lock;if(auto*s=asSound(a))return s->playing;return false;}

// Additional raylib-compatible host services required by upstream runtime.
void SetExitKey(int k){exitKey=k;}
void SetWindowTitle(const char*t){if(window&&t)SDL_SetWindowTitle(window,t);}
void SetWindowSize(int,int){} // Physical Switch remains fullscreen.
void SetWindowPosition(int,int){}
Vector2 GetWindowPosition(){return {0,0};}
int GetCurrentMonitor(){return 0;}
Vector2 GetMonitorPosition(int){return {0,0};}
int GetMonitorWidth(int){return GetScreenWidth();}
int GetMonitorHeight(int){return GetScreenHeight();}
int GetMonitorRefreshRate(int){return displayRefresh;}
void ToggleFullscreen(){}
void SetWindowState(unsigned flags){configFlags|=flags;}
void ClearWindowState(unsigned flags){configFlags&=~flags;}
bool IsWindowState(unsigned flags){return (configFlags&flags)==flags;}
bool IsWindowFocused(){return IsWindowReady()&&!quitting;}
void* GetWindowHandle(){return nullptr;}
bool IsKeyPressed(int k){return k>=0&&k<static_cast<int>(pressedKeys.size())&&pressedKeys[k].load();}
int GetKeyPressed(){while(nextPressedKey<pressedKeys.size()){const auto k=nextPressedKey++;if(pressedKeys[k].load())return static_cast<int>(k);}return 0;}
bool IsGamepadButtonPressed(int g,int b){return IsGamepadButtonDown(g,b)&&!(previousButtons.load()&bit(b));}
const char* GetGamepadName(int g){return IsGamepadAvailable(g)?"Nintendo Switch controller":nullptr;}
int SetGamepadMappings(const char*){return 0;} // libnx physical mappings are authoritative.
bool IsMouseButtonDown(int){return false;}
bool IsMouseButtonPressed(int){return false;}
Vector2 GetMouseDelta(){return {0,0};}
float GetMouseWheelMove(){return 0.f;}
void DisableCursor(){}
void EnableCursor(){}
void SetAudioStreamBufferSizeDefault(int){} // Native audout ring has fixed block length.
void SetMasterVolume(float v){masterVolume.store(std::clamp(v,0.f,1.f),std::memory_order_relaxed);}
Wave LoadWave(const char* name){
    SDL_AudioSpec spec;Uint8 *data=nullptr;Uint32 size=0;
    if(!name||!SDL_LoadWAV(name,&spec,&data,&size))return {};
    if(spec.format!=AUDIO_S16LSB||!spec.channels||spec.channels>2){SDL_FreeWAV(data);return {};}
    return {size/(2u*spec.channels),static_cast<unsigned>(spec.freq),16,spec.channels,data};
}
Color Fade(Color c,float alpha){c.a=static_cast<uint8_t>(std::clamp(alpha,0.f,1.f)*255.f);return c;}
void DrawRectangleRec(Rectangle r,Color c){if(renderer){SDL_FRect rect{r.x,r.y,r.width,r.height};SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);SDL_SetRenderDrawColor(renderer,c.r,c.g,c.b,c.a);SDL_RenderFillRectF(renderer,&rect);}}
void DrawRectangle(int x,int y,int w,int h,Color c){DrawRectangleRec({float(x),float(y),float(w),float(h)},c);}
void DrawRectangleRounded(Rectangle r,float,int,Color c){DrawRectangleRec(r,c);}
Font GetFontDefault(){return {};}
Vector2 MeasureTextEx(Font,const char* text,float size,float spacing){return {text?static_cast<float>(std::strlen(text))*(size*.6f+spacing):0.f,size};}
// The PS2's actual fonts are already in its framebuffer. This initial host
// bridge does not add desktop overlay text or Windows font resources.
void DrawTextEx(Font,const char*,Vector2,float,float,Color){}
void BeginBlendMode(int mode){textureBlend=mode==BLEND_CUSTOM?SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE,SDL_BLENDOPERATION_MAXIMUM,SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE,SDL_BLENDOPERATION_MAXIMUM):SDL_BLENDMODE_BLEND;}
void EndBlendMode(){textureBlend=SDL_BLENDMODE_NONE;}
extern "C" void rlDrawRenderBatchActive(){if(renderer)SDL_RenderFlush(renderer);}
extern "C" void rlSetBlendFactors(int,int,int){} // Upstream only requests MAX, handled above.
Image LoadImageFromScreen(){
    if(!renderer)return {};int w=0,h=0;SDL_GetRendererOutputSize(renderer,&w,&h);
    Image img=GenImageColor(w,h,BLACK);
    if(!img.data||SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_RGBA32,img.data,w*4)!=0){UnloadImage(img);return {};}
    return img;
}
Image LoadImageFromTexture(Texture2D t){
    if(!renderer||!obj(t))return {};
    SDL_Texture *old=SDL_GetRenderTarget(renderer);
    if(SDL_SetRenderTarget(renderer,obj(t))!=0)return {};
    Image img=GenImageColor(t.width,t.height,BLACK);
    if(!img.data||SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_RGBA32,img.data,t.width*4)!=0){UnloadImage(img);img={};}
    SDL_SetRenderTarget(renderer,old);return img;
}

bool IsShaderValid(Shader s){return s.id!=0;}
void WaveFormat(Wave* w,int rate,int bits,int channels){
    if(!w||!w->data||!w->frameCount)return;
    auto fail=[&](){UnloadWave(*w);*w={};};
    if(bits!=16||w->sampleSize!=16||channels<1||channels>2||w->channels<1||w->channels>2||rate<=0){fail();return;}
    if(w->sampleRate==static_cast<unsigned>(rate)&&w->channels==static_cast<unsigned>(channels))return;
    SDL_AudioCVT cvt{};
    if(SDL_BuildAudioCVT(&cvt,AUDIO_S16LSB,static_cast<Uint8>(w->channels),static_cast<int>(w->sampleRate),
                         AUDIO_S16LSB,static_cast<Uint8>(channels),rate)<0){fail();return;}
    const size_t bytes=static_cast<size_t>(w->frameCount)*w->channels*2u;
    if(cvt.len_mult<1||bytes>static_cast<size_t>(std::numeric_limits<int>::max()/cvt.len_mult)){fail();return;}
    cvt.buf=static_cast<Uint8*>(SDL_malloc(bytes*static_cast<size_t>(cvt.len_mult)));
    if(!cvt.buf){fail();return;}
    std::memcpy(cvt.buf,w->data,bytes);cvt.len=static_cast<int>(bytes);
    if(SDL_ConvertAudio(&cvt)<0){SDL_free(cvt.buf);fail();return;}
    UnloadWave(*w);*w={static_cast<unsigned>(cvt.len_cvt/(2*channels)),static_cast<unsigned>(rate),16,static_cast<unsigned>(channels),cvt.buf};
}
