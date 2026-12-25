// SPDX-License-Identifier: GPL-3.0-or-later
// Generic native Shinobi front for the existing un5-nx PCSX2 GS library.
// Source-derived device setup and PCRTC sequencing from un5gs.
// RRV ABI 5: staged GIF stream, owner-thread serial calls, direct GPU present.
#include "rrv_pcsx2_gs_bridge.h"
#include "un5gs.h"
#include "GS/GS.h"
#include "GS/GSState.h"
#include "GS/GSPerfMon.h"
#include "GS/Renderers/HW/GSRendererHW.h"
#include "GS/Renderers/OpenGL/GSDeviceOGL.h"
#include "GS/Renderers/Vulkan/GSDeviceVK.h"
#include "GS/Renderers/Vulkan/shinobi_vk_fg_liveness.h"
#ifdef PS2X_UN5_DEKO
#include "deko3d/GSDeviceDK.h"
#endif
#include "common/Console.h"
#include "common/HostSys.h"
#include "present_phase_gate.h"
#include "real_present_gate.h"
#include "real_present_gate41.h"
#include "real_present_gate47.h"
#include "real_present_gate48.h"
#include <chrono>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <thread>
#include <memory>
#include <vector>
#include <sys/stat.h>

Pcsx2Config::GSOptions GSConfig;
extern bool g_un5_honour_scanmsk;
extern u64 g_un5_presents, g_un5_gpu_behind, g_un5_kicks, g_un5_indices;
extern u64 g_shinobi_skip_duplicate, g_shinobi_skip_throttle, g_shinobi_skip_device, g_shinobi_blank_merge;
bool g_shinobi_probe=false;
bool g_shinobi_fg_source_probe=false;
extern "C" void ps2x_switch_gs_crtc(u64,u64,u64,u64,u64,u64,u64,u64,u32,u32,u32,u64,u64);
extern "C" void ps2x_switch_gs_merge_probe(u64,u32,u32,u32,u64,u32);
extern double g_un5_draw_ms, g_un5_render_ms, g_un5_swap_ms, g_un5_program_ms;
#ifdef PS2X_UN5_DEKO
extern bool g_un5_dk_full_barrier;
extern u64 g_shinobi_dk_shader_compile_attempts, g_shinobi_dk_shader_compile_success,
           g_shinobi_dk_shader_compile_fail, g_shinobi_dk_shader_skipped;
#endif
namespace {
alignas(16) GSPrivRegSet privileged{};
bool deko = false;
bool vulkan = false;
bool realOnly=false,realBypassGateOnce=false,realPaced=false;
bool opened = false;
bool capPresentation = true;
bool legacyGate = true, pacedGate=false, fifoGate=false, fgEnabled=false, fgAllFields=false, fgSourceOnly=false;
u64 fgVKLastSwap=0,fgVKLastSelected=0,fgVKGeometry1=0,fgVKGeometry2=0,fgVKMode=0;
u32 fgVKLastBase=0;bool fgVKHadSelected=false,fgVKHaveGeometry=false,fgVKJustDisabled=false;
bool fgSavedLegacy=true,fgSavedPaced=false,fgSavedFIFO=false,fgSavedCap=true;
u64 fgStamp=0,fgId=0,fgField=0,fgDisp1=0,fgDisp2=0;u32 fgParity=0;
bool realTargetSource=false,realSourceKnown=false,realSourceValid=false;
u32 realSourceBase=0,realSourceReq=0;
u64 realSourceLast=0,realSourceSwap=0,realSourceSeq=0,realSourceFields=0,realSourceTargets=0,realSourceNoSwap=0,realSourceSwapSame=0,realSourceCandidates=0;

PresentPhaseGate phaseGate;
RealPresentGate realGate;
RealPresentGate41 realGate41;
bool useRealGate41=true,useRealGate47=true;
RealPresentGate47 realGate47;
RealPresentGate48 realGate48;
bool useRealGate48=true;
u64 realFields=0,realSkipped=0,realStale=0,realFallback=0,realLastLog=0;
u64 realNow(){return u64(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
bool realSkip(){
 const auto now=realNow();++realFields;
 if(RealPresentGate::isStale(now,fgStamp))++realStale;
 const bool skip=useRealGate48?realGate48.skip(now,fgStamp,fgId,capPresentation):useRealGate47?realGate47.skip(now,fgStamp,fgId,capPresentation):useRealGate41?realGate41.skip(now,fgStamp,fgId,capPresentation):realGate.skip(now,fgStamp,capPresentation);realSkipped+=skip;
 if(!realLastLog||now-realLastLog>=5000000000ull){
  realLastLog=now;const u64 age=fgStamp&&now>=fgStamp?(now-fgStamp)/1000000ull:0;
  if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"[real37] fields=%llu gated=%llu stale_fields=%llu fallback=%llu source_age_ms=%llu no_interpolation=1\n",(unsigned long long)realFields,(unsigned long long)realSkipped,(unsigned long long)realStale,(unsigned long long)realFallback,(unsigned long long)age);if(useRealGate48)fprintf(f,"[real48] attempts=%llu submitted=%llu id_changes=%llu source_changes=%llu fresh_early=%llu fresh_limited=%llu gap=%llu repeat=%llu budget=%llu stale=%llu no_submit=%llu id=%llu\n",(unsigned long long)realGate48.ready,(unsigned long long)realGate48.submitted,(unsigned long long)realGate48.newIds,(unsigned long long)realGate48.sourceChanges,(unsigned long long)realGate48.freshEarly,(unsigned long long)realGate48.freshLimited,(unsigned long long)realGate48.gap,(unsigned long long)realGate48.repeat,(unsigned long long)realGate48.limited,(unsigned long long)realGate48.stale,(unsigned long long)realGate48.failed,(unsigned long long)fgId);else if(useRealGate47)fprintf(f,"[real47] attempts=%llu submitted=%llu id_changes=%llu repeated_ids=%llu unknown_ids=%llu reserved=%llu budget=%llu gap=%llu stale=%llu no_submit=%llu id=%llu\n",(unsigned long long)realGate47.ready,(unsigned long long)realGate47.submitted,(unsigned long long)realGate47.newIds,(unsigned long long)realGate47.repeatedIds,(unsigned long long)realGate47.unknownIds,(unsigned long long)realGate47.reserved,(unsigned long long)realGate47.limited,(unsigned long long)realGate47.gap,(unsigned long long)realGate47.stale,(unsigned long long)realGate47.failed,(unsigned long long)fgId);if(useRealGate48){fprintf(f,"[real48-pacing] unique_intervals=%llu p95_ms=%u max_ms=%.3f over34ms=%llu over50ms=%llu\n",(unsigned long long)realGate48.windowGaps,realGate48.p95(),double(realGate48.maxGap)/1e6,(unsigned long long)realGate48.over34,(unsigned long long)realGate48.over50);realGate48.clearWindow();}else if(useRealGate47){fprintf(f,"[real47-pacing] unique_intervals=%llu p95_ms=%u max_ms=%.3f over34ms=%llu over50ms=%llu\n",(unsigned long long)realGate47.windowGaps,realGate47.p95(),double(realGate47.maxGap)/1e6,(unsigned long long)realGate47.over34,(unsigned long long)realGate47.over50);realGate47.clearWindow();}else if(useRealGate41)fprintf(f,"[real41] ready=%llu repeat=%llu budget=%llu gap=%llu stale=%llu id=%llu\n",(unsigned long long)realGate41.ready,(unsigned long long)realGate41.repeat,(unsigned long long)realGate41.limited,(unsigned long long)realGate41.gap,(unsigned long long)realGate41.stale,(unsigned long long)fgId);fclose(f);}
 }
 return skip;
}
u64 gifRemain=0, gifCross=0;
int gifPath=0;
std::array<u32,16384> fgDrawsByBase{};u64 fgTotalDraws=0,fgProbeFields=0,fgSelectedDraws=0,fgAllDraws=0,fgSelectedWritten=0,fgSelectedLastChanged=0,fgPrevSelectedLast=0;u32 fgSelectedBase=0,fgSelectedReq=0,fgSelectedAge=0;u64 fgSelectedLast=0;bool fgSelectedValid=false;
extern "C" void ps2x_switch_fg_target_diag(u64,u64,u64,u64,u64,u32,u32,u32,u64);
void fgFinishField(){
 if(!g_shinobi_fg_source_probe)return;
 ++fgProbeFields;fgAllDraws+=fgTotalDraws;
 if(fgSelectedValid){const auto d=fgSelectedBase<fgDrawsByBase.size()?fgDrawsByBase[fgSelectedBase]:0u;fgSelectedDraws+=d;fgSelectedWritten+=(d>0);fgSelectedLastChanged+=(fgSelectedLast!=fgPrevSelectedLast);fgPrevSelectedLast=fgSelectedLast;}
 if(fgProbeFields%300==1)ps2x_switch_fg_target_diag(fgProbeFields,fgSelectedWritten,fgSelectedLastChanged,fgSelectedDraws,fgAllDraws,fgSelectedReq,fgSelectedBase,fgSelectedAge,fgSelectedLast);
 fgDrawsByBase.fill(0);fgTotalDraws=0;fgSelectedValid=false;
}
void trackGif(int path,const void* data,u32 qwords)
{
    if (gifRemain && gifPath!=path) ++gifCross;
    const auto* bytes=static_cast<const u8*>(data);
    while(qwords)
    {
        if(gifRemain)
        {
            const u64 n=std::min<u64>(gifRemain,qwords);
            gifRemain-=n;qwords-=static_cast<u32>(n);bytes+=n*16;
            if(!gifRemain)gifPath=0;
        }
        else
        {
            u64 tag;std::memcpy(&tag,bytes,8);bytes+=16;--qwords;
            const u64 loops=tag&0x7fff,flg=(tag>>58)&3,nreg=((tag>>60)&15)?((tag>>60)&15):16;
            gifRemain=flg==0 ? loops*nreg : flg==1 ? (loops*nreg+1)/2 : loops;
            gifPath=gifRemain?path:0;
        }
    }
}

constexpr u32 memoryBytes = RRV_PCSX2_GS_BRIDGE_LOCAL_MEMORY_BYTES;
void err(char* out, u32 cap, const char* msg) { if (out && cap) std::snprintf(out, cap, "%s", msg); }
void setup()
{
	GSConfig.Renderer = GSRendererType::OGL;
	GSConfig.SkipDuplicateFrames = false;
	GSConfig.UpscaleMultiplier = 1.0f;
	GSConfig.LinearPresent = GSPostBilinearMode::BilinearSmooth;
	GSConfig.AccurateBlendingUnit = AccBlendLevel::Basic;
	GSConfig.UserHacks_HalfPixelOffset = GSHalfPixelOffset::Off;
	GSConfig.UserHacks_NativeScaling = GSNativeScaling::Off;
	GSConfig.InterlaceMode = GSInterlaceMode::Automatic;
	GSConfig.HWDownloadMode = GSHardwareDownloadMode::Enabled;
	g_un5_honour_scanmsk = true;
#ifdef PS2X_UN5_DEKO
	g_un5_dk_full_barrier = false;
#endif
	GSConfig.AspectRatio = AspectRatioType::R4_3;
	EmuConfig.CurrentAspectRatio = AspectRatioType::R4_3;
	EmuConfig.CurrentCustomAspectRatio = 0.0f;
	mkdir("sdmc:/switch/Shinobi/cache", 0777);
	mkdir("sdmc:/switch/Shinobi/shaders-dk", 0777);
	mkdir("sdmc:/switch/Shinobi/shaders-dk-missing", 0777);
}
void scatter(const u64* regs, u32 parity)
{
	static constexpr size_t offsets[] = {
		offsetof(GSPrivRegSet, PMODE), offsetof(GSPrivRegSet, SMODE1), offsetof(GSPrivRegSet, SMODE2),
		offsetof(GSPrivRegSet, SRFSH), offsetof(GSPrivRegSet, SYNCH1), offsetof(GSPrivRegSet, SYNCH2),
		offsetof(GSPrivRegSet, SYNCV), offsetof(GSPrivRegSet, DISP[0].DISPFB), offsetof(GSPrivRegSet, DISP[0].DISPLAY),
		offsetof(GSPrivRegSet, DISP[1].DISPFB), offsetof(GSPrivRegSet, DISP[1].DISPLAY),
		offsetof(GSPrivRegSet, EXTBUF), offsetof(GSPrivRegSet, EXTDATA), offsetof(GSPrivRegSet, EXTWRITE),
		offsetof(GSPrivRegSet, BGCOLOR), offsetof(GSPrivRegSet, CSR), offsetof(GSPrivRegSet, IMR),
		offsetof(GSPrivRegSet, BUSDIR), offsetof(GSPrivRegSet, SIGLBLID)};
	static_assert(sizeof(offsets)/sizeof(offsets[0]) == RRV_PCSX2_GS_BRIDGE_PRIV_REG_COUNT);
	static_assert(sizeof(GSPrivRegSet)==0x2000);
	for (size_t i=0;i<19;i++) std::memcpy(reinterpret_cast<u8*>(&privileged)+offsets[i], &regs[i], 8);
	privileged.CSR.rFIELD = parity;
}
}
extern "C" bool ps2x_switch_real_present_active(){return realOnly;}
extern "C" bool ps2x_switch_paced_present_skip()
{
    if(realOnly){
        if(realBypassGateOnce){realBypassGateOnce=false;return false;}
        return realSkip();
    }
    if(vulkan&&(fgEnabled||fgVKJustDisabled)){
        // Reached only when GSRenderer's capture hook declined or Merge was
        // blank. Do not present stale history; allow original field path using
        // the same cap as the GPU owner pump.
        auto* device=GSDeviceVK::GetInstance();
        device->FGForgetHistory("blank or declined FG capture");
        fgVKJustDisabled=false;
        return device->FGSkipBaselinePresent();
    }
    return (pacedGate||fgEnabled) && phaseGate.skip(GetCPUTicks(),GetTickFrequency()/60u);
}
namespace un5gs {
bool open()
{
	if (opened) return false;
	setup();
	std::memset(&privileged, 0, sizeof(privileged));
    const char* renderer=std::getenv("PS2X_SWITCH_GS_DEVICE");
    vulkan=renderer&&std::strcmp(renderer,"vulkan")==0;
    deko=false;
    if(vulkan){
        if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","w")){fprintf(f,"Shinobi native PCSX2 Vulkan NVK26.2.4 experimental 0.3.7\n");fclose(f);}
        GSConfig.Renderer=GSRendererType::VK;
        EmuFolders::Cache="sdmc:/switch/Shinobi/cache/vulkan-modern";
        mkdir(EmuFolders::Cache.c_str(),0777);
        g_gs_device=std::make_unique<GSDeviceVK>();
    }
#ifdef PS2X_UN5_DEKO
    else if(!renderer||std::strcmp(renderer,"ogl")!=0){deko=true;g_gs_device=std::make_unique<GSDeviceDK>();}
#endif
    else g_gs_device=std::make_unique<GSDeviceOGL>();

	// Cap presentation using native FIFO only. The PCSX2 elapsed-time
    // drop gate competes with the real swap interval and can starve fields.
    // Keep every field, with no guest scheduler or VBlank timing changes.
    struct stat fpsMarker{};
    capPresentation = stat("sdmc:/switch/Shinobi/uncapped-gs", &fpsMarker) != 0;
    const bool explicitLegacy=stat("sdmc:/switch/Shinobi/legacy-fps-gate",&fpsMarker)==0;
    pacedGate = capPresentation && !explicitLegacy && stat("sdmc:/switch/Shinobi/paced-gs",&fpsMarker)==0;
    fifoGate = capPresentation && !explicitLegacy && !pacedGate && stat("sdmc:/switch/Shinobi/fifo-gs",&fpsMarker)==0;
    legacyGate = capPresentation && !pacedGate && !fifoGate;
    // Normal launcher settings override normal pacing markers for this
    // launch only; X legacy mode leaves env unset and markers unchanged.
    if (const char* pacing = std::getenv("PS2X_SWITCH_PACING")) {
        const bool legacy=std::strcmp(pacing,"legacy")==0;
        const bool fifo=std::strcmp(pacing,"fifo")==0;
        const bool paced=std::strcmp(pacing,"paced")==0;
        const bool uncapped=std::strcmp(pacing,"uncapped")==0;
        if(legacy||fifo||paced||uncapped){
            capPresentation=!uncapped; legacyGate=legacy; fifoGate=fifo; pacedGate=paced;
        }
    }
    fgEnabled=(deko||vulkan) && stat("sdmc:/switch/Shinobi/framegen-gs",&fpsMarker)==0;
    fgAllFields=fgEnabled && stat("sdmc:/switch/Shinobi/fg-all-fields",&fpsMarker)==0;
    fgSourceOnly=fgEnabled && stat("sdmc:/switch/Shinobi/fg-source-only",&fpsMarker)==0;
    if (const char* fg = std::getenv("PS2X_SWITCH_FRAMEGEN")) {
        const bool off=std::strcmp(fg,"off")==0;
        const bool anchored=std::strcmp(fg,"anchored")==0;
        const bool all=std::strcmp(fg,"all")==0;
        const bool source=std::strcmp(fg,"source")==0;
        if(off||anchored||all||source){
            fgEnabled=(deko||vulkan)&&!off;
            fgAllFields=fgEnabled&&(all||source);
            fgSourceOnly=fgEnabled&&source;
        }
    }
    g_shinobi_fg_source_probe=fgEnabled && (vulkan||stat("sdmc:/switch/Shinobi/fg-probe",&fpsMarker)==0); // Vulkan uses selected-target write counters, never CPU readback
    fgVKLastSwap=fgVKLastSelected=0;fgVKLastBase=0;fgVKHadSelected=false;fgVKHaveGeometry=false;fgVKJustDisabled=false;
    fgSavedLegacy=legacyGate;fgSavedPaced=pacedGate;fgSavedFIFO=fifoGate;fgSavedCap=capPresentation;
    // In real-only Vulkan mode, a synchronous FIFO wait on every field
    // caused several seconds of VIF marker backlog on a real Switch.
    // Use the display cap through an owner-thread nonblocking gate instead.
    realOnly=vulkan&&!fgEnabled&&stat("sdmc:/switch/Shinobi/vk-legacy-present",&fpsMarker)!=0;
    realPaced=realOnly&&stat("sdmc:/switch/Shinobi/vk-pace30",&fpsMarker)==0;
    realTargetSource=realPaced&&stat("sdmc:/switch/Shinobi/vk-target-source",&fpsMarker)==0;
    if(realPaced)g_shinobi_fg_source_probe=true;
    realSourceKnown=realSourceValid=false;realSourceBase=realSourceReq=0;realSourceLast=realSourceSwap=realSourceSeq=realSourceFields=realSourceTargets=realSourceNoSwap=realSourceSwapSame=realSourceCandidates=0;

    // Pace30 submits at 30Hz (half the panel rate). Use display-synchronised
    // FIFO with the same bounded nonblocking acquire; keep the immediate
    // path selectable if a driver has a FIFO-specific issue.
    const bool realDisplaySync=realPaced&&stat("sdmc:/switch/Shinobi/vk-display-immediate",&fpsMarker)!=0;
    struct stat realGate41Marker{};useRealGate41=stat("sdmc:/switch/Shinobi/vk-real-gate-044",&realGate41Marker)!=0;useRealGate47=useRealGate41&&stat("sdmc:/switch/Shinobi/vk-real-gate-046",&realGate41Marker)!=0;useRealGate48=useRealGate47&&stat("sdmc:/switch/Shinobi/vk-real-gate-047",&realGate41Marker)!=0;realBypassGateOnce=false;realGate={};realGate41={};realGate47={};realGate48={};realFields=realSkipped=realStale=realFallback=realLastLog=0;
    if(realOnly){
        legacyGate=pacedGate=fifoGate=false;
        if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"[real37] genuine source only; cap=%u; nonblocking acquire; backlog drain\n",unsigned(capPresentation?60:0));fclose(f);}
    }
    if(fgEnabled){legacyGate=pacedGate=fifoGate=false;capPresentation=true;}
    g_shinobi_probe=stat("sdmc:/switch/Shinobi/gs-probe",&fpsMarker)==0;
    phaseGate={};gifRemain=gifCross=0;gifPath=0;
    if(vulkan){if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"creating device, shader cache, swapchain; first launch may be slow\n");fclose(f);}}
    if (!g_gs_device->Create((legacyGate||fifoGate||realDisplaySync) ? GSVSyncMode::FIFO : GSVSyncMode::Disabled,
                             legacyGate))
	{
		if(vulkan){if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"GSDeviceVK::Create FAILED\n");fclose(f);}}
        g_gs_device.reset();
		return false;
	}
	if(vulkan){if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"GSDeviceVK::Create OK\n");fclose(f);}}
    g_gs_renderer = std::make_unique<GSRendererHW>();
	g_gs_renderer->SetRegsMem(reinterpret_cast<u8*>(&privileged));
	g_gs_renderer->ResetPCRTC();
	g_gs_renderer->UpdateRenderFixes();
	opened = true;
	return true;
}
void close()
{
	if (g_gs_renderer) { g_gs_renderer->Destroy(); g_gs_renderer.reset(); }
	if (g_gs_device) { g_gs_device->Destroy(); g_gs_device.reset(); }
	opened = false;
}
void transfer(int path, const void* data, u32 qwords)
{
	// Post-arbitration staging, one continuous decoder. Path IDs diagnostic.
	if(g_shinobi_probe)trackGif(path,data,qwords);
	g_gs_renderer->Transfer<3>(static_cast<const u8*>(data), qwords);
}
u8* privileged_registers() { return reinterpret_cast<u8*>(&privileged); }
void write_csr(u32 csr) { g_gs_renderer->WriteCSR(csr); }
void vsync(u32 field, bool registers_written)
{
	GSRenderer& r = *g_gs_renderer;
	r.PCRTCDisplays.SetVideoMode(r.GetVideoMode());
	r.PCRTCDisplays.EnableDisplays(r.m_regs->PMODE, r.m_regs->SMODE2, r.isReallyInterlaced());
	r.PCRTCDisplays.SetRects(0, r.m_regs->DISP[0].DISPLAY, r.m_regs->DISP[0].DISPFB);
	r.PCRTCDisplays.SetRects(1, r.m_regs->DISP[1].DISPLAY, r.m_regs->DISP[1].DISPFB);
	r.PCRTCDisplays.CheckSameSource();
	r.PCRTCDisplays.CalculateDisplayOffset(r.m_scanmask_used);
	r.PCRTCDisplays.CalculateFramebufferOffset(r.m_scanmask_used, r.m_regs->DISP[0].DISPFB, r.m_regs->DISP[1].DISPFB);
	r.Flush(GSState::VSYNC);
	r.VSync(field, registers_written, r.IsIdleFrame());
}
void read_fifo(void* data, u32 qwords)
{
	auto* out = static_cast<u8*>(data);
	g_gs_renderer->InitReadFIFO(out,qwords);
	g_gs_renderer->ReadFIFO(out,qwords);
}
}

struct RrvPcsx2GsBridge {
	std::thread::id owner = std::this_thread::get_id();
	std::vector<u32> alignedGif;
	std::vector<u32> pixels;
	u64 fields = 0, readbacks = 0, readbackFailures = 0, gifBytes = 0, gifSubmits = 0;
};
namespace {
RrvPcsx2GsBridge* live = nullptr;
bool valid(RrvPcsx2GsBridge* p, char* e, u32 n)
{
	if (!p || p != live || p->owner != std::this_thread::get_id())
	{ err(e,n,"invalid GS handle or non-owner thread"); return false; }
	return true;
}
}
// Owner thread only: actual backend EndPresent count, not guest fields.
// Owner thread only, cumulative. Counts: fields, GIF submits/bytes,
// readbacks/fails, kicks/indices, GPU busy on present, shader attempt/success/fail/skip.
// Inclusive milliseconds: draw/render/swap/program.
extern "C" int rrv_pcsx2_gs_bridge_metrics(u64* c, u32 nc, double* t, u32 nt)
{
    if (!live || live->owner != std::this_thread::get_id() || !c || !t || nc<12 || nt<4)
        return 0;
    c[0]=live->fields; c[1]=live->gifSubmits; c[2]=live->gifBytes;
    c[3]=live->readbacks; c[4]=live->readbackFailures; c[5]=g_un5_kicks;
    c[6]=g_un5_indices; c[7]=g_un5_gpu_behind;
#ifdef PS2X_UN5_DEKO
    c[8]=g_shinobi_dk_shader_compile_attempts; c[9]=g_shinobi_dk_shader_compile_success;
    c[10]=g_shinobi_dk_shader_compile_fail; c[11]=g_shinobi_dk_shader_skipped;
#else
    c[8]=c[9]=c[10]=c[11]=0;
#endif
    if (nc >= 15) { c[12]=g_shinobi_skip_duplicate; c[13]=g_shinobi_skip_throttle; c[14]=g_shinobi_skip_device; }
    if (nc >= 16) c[15]=g_shinobi_blank_merge;
    t[0]=g_un5_draw_ms; t[1]=g_un5_render_ms; t[2]=g_un5_swap_ms; t[3]=g_un5_program_ms;
    return 1;
}
extern "C" u64 rrv_pcsx2_gs_bridge_present_count() { return g_un5_presents; }
extern "C" u32 rrv_pcsx2_gs_bridge_present_cap() { return capPresentation ? 60u : 0u; }
extern "C" u32 rrv_pcsx2_gs_bridge_version() { return RRV_PCSX2_GS_BRIDGE_ABI_VERSION; }
extern "C" RrvPcsx2GsBridge* rrv_pcsx2_gs_bridge_create(const RrvPcsx2GsBridgeConfig* cfg,
	RrvPcsx2GsBridgeCapabilities* caps, char* e, u32 n)
{
	if (!cfg || cfg->struct_size < sizeof(*cfg) || !caps || caps->struct_size < sizeof(*caps) || live)
	{ err(e,n,"invalid config or GS already open"); return nullptr; }
	caps->supported_render_modes = RRV_PCSX2_GS_RENDER_MODE_CAP_FIELD;
	caps->renderer_kind = RRV_PCSX2_GS_RENDERER_AUTO;
	caps->capability_flags = 0;
	caps->renderer_name = "Switch PCSX2 hardware";
	if (cfg->presentation_mode != RRV_PCSX2_GS_PRESENTATION_DIRECT_GPU ||
		cfg->gs_render_mode != RRV_PCSX2_GS_RENDER_MODE_FIELD || cfg->renderer_kind != RRV_PCSX2_GS_RENDERER_AUTO)
	{ err(e,n,"requires native direct GPU field mode"); return nullptr; }
	auto p=std::make_unique<RrvPcsx2GsBridge>();
	if (!un5gs::open()) { err(e,n,"native GS device creation failed (resources/shader pack?)"); return nullptr; }
	struct stat wideMarker{};
	caps->renderer_name = vulkan ? (fgEnabled ? "PCSX2 Vulkan NVK26.2.4 0.3.7 GPU framegen" : realOnly ? "PCSX2 Vulkan NVK26.2.4 0.3.7 real frames" : "PCSX2 Vulkan NVK26.2.4 experimental 0.3.7") : fgEnabled ? (fgSourceOnly ? "PCSX2 Deko3D 0.2.3 source-only fields" : fgAllFields ? "PCSX2 Deko3D 0.2.3 all-fields framegen" : stat("sdmc:/switch/Shinobi/fg-wide-motion",&wideMarker)==0 ? "PCSX2 Deko3D 0.2.3 anchored framegen (wide requested)" : "PCSX2 Deko3D 0.2.3 anchored framegen") : deko ? (legacyGate ? "PCSX2 Deko3D 0.1.7 legacy gate" : pacedGate ? "PCSX2 Deko3D 0.1.7 paced" : fifoGate ? "PCSX2 Deko3D 0.1.7 FIFO" : "PCSX2 Deko3D 0.1.7 uncapped")
        : (legacyGate ? "PCSX2 OpenGL 0.1.7 legacy gate" : pacedGate ? "PCSX2 OpenGL 0.1.7 paced" : fifoGate ? "PCSX2 OpenGL 0.1.7 FIFO" : "PCSX2 OpenGL 0.1.7 uncapped");
	caps->capability_flags = RRV_PCSX2_GS_CAP_HARDWARE_GS | RRV_PCSX2_GS_CAP_DIRECT_PRESENT | RRV_PCSX2_GS_CAP_ON_DEMAND_CAPTURE;
	live=p.release();
	std::fprintf(stderr,"[pcsx2gs-native] %s field renderer ready; direct presents, no per-frame readback\n",caps->renderer_name);
	return live;
}
extern "C" void rrv_pcsx2_gs_bridge_destroy(RrvPcsx2GsBridge* p)
{
	if (!valid(p,nullptr,0)) return;
	un5gs::close(); live=nullptr; delete p;
}
extern "C" int rrv_pcsx2_gs_bridge_submit(RrvPcsx2GsBridge* p,u32 path,const u8* bytes,u32 size,char* e,u32 n)
{
	if (!valid(p,e,n) || path<1 || path>3 || !bytes || !size || size%16)
	{ err(e,n,"invalid GIF payload"); return 0; }
	// Caller normally aligns buffer, but ABI permits unaligned addresses.
	if (reinterpret_cast<uintptr_t>(bytes)&15) {
		p->alignedGif.resize((size+15)/4+4);
		auto* aligned=reinterpret_cast<u8*>((reinterpret_cast<uintptr_t>(p->alignedGif.data())+15)&~uintptr_t(15));
		std::memcpy(aligned,bytes,size); bytes=aligned;
	}
	un5gs::transfer(path,bytes,size/16); p->gifSubmits++; p->gifBytes += size; return 1;
}
extern "C" bool ps2x_switch_wide_native_present();
extern "C" int rrv_pcsx2_gs_bridge_vsync(RrvPcsx2GsBridge* p,const u64* regs,u64 fieldIndex,u32 parity,char* e,u32 n)
{
	if (!valid(p,e,n) || !regs || parity>1) { err(e,n,"invalid field"); return 0; }
	fgField=fieldIndex+1;fgParity=parity;fgDisp1=regs[7];fgDisp2=regs[9];
    if((fgEnabled||realPaced)&&vulkan){
     // Ignore normal double-buffer FBP flips. Pitch/format/interlace changes
     // cannot safely interpolate across old source history.
     const u64 geometry1=fgDisp1&0xffe00ull,geometry2=fgDisp2&0xffe00ull,mode=regs[2]&3ull;
     if(fgVKHaveGeometry&&(geometry1!=fgVKGeometry1||geometry2!=fgVKGeometry2||mode!=fgVKMode))
      {if(realPaced)GSDeviceVK::GetInstance()->RealPacedReset();else GSDeviceVK::GetInstance()->FGForgetHistory("CRTC format/pitch/interlace transition");}
     fgVKGeometry1=geometry1;fgVKGeometry2=geometry2;fgVKMode=mode;fgVKHaveGeometry=true;
    }
    const char* aspectChoice=std::getenv("PS2X_SWITCH_ASPECT");
    const bool stretch=aspectChoice && std::strcmp(aspectChoice,"stretch")==0;
    const auto displayAspect=stretch ? AspectRatioType::Stretch : ps2x_switch_wide_native_present() ? AspectRatioType::R16_9 : AspectRatioType::R4_3;
    if (EmuConfig.CurrentAspectRatio!=displayAspect)
    {
#ifdef PS2X_UN5_DEKO
        if (fgEnabled&&deko) GSDeviceDK::GetInstance()->FGReset();
#endif
        if((fgEnabled||realPaced)&&vulkan)GSDeviceVK::GetInstance()->FGReset();
        EmuConfig.CurrentAspectRatio=displayAspect;
        GSConfig.AspectRatio=displayAspect;
        std::fprintf(stderr,"[wide] native presentation %s\n",stretch?"stretch":displayAspect==AspectRatioType::R16_9?"16:9":"4:3");
    }
    scatter(regs,parity); un5gs::vsync(1u-parity,true); p->fields++; fgFinishField();
    if (p->fields<=3 || p->fields%300u==0u)
    {
        const auto* tex=g_gs_device->GetCurrent();
        const u32 w=tex?tex->GetWidth():0,h=tex?tex->GetHeight():0;
        ps2x_switch_gs_crtc(p->fields,regs[0],regs[2],regs[7],regs[8],regs[9],regs[10],regs[14],parity,w,h,gifRemain,gifCross);
        if(g_shinobi_probe && tex && p->fields%300u==0u)
        {
            u32 pw=0,ph=0,nz=0;u64 hash=1469598103934665603ull;
            std::vector<u32> pixels;
            const bool ok=g_gs_renderer->SaveSnapshotToMemory(64,64,true,false,&pw,&ph,&pixels);
            if(ok && pw<=128 && ph<=128 && pixels.size()==u64(pw)*ph)
            {
                for(u32 c:pixels){const u32 rgb=c&0x00ffffffu;nz+=rgb!=0;hash=(hash^rgb)*1099511628211ull;}
                ps2x_switch_gs_merge_probe(p->fields,pw,ph,nz,hash,1);
            }
            else ps2x_switch_gs_merge_probe(p->fields,pw,ph,0,0,0);
        }
    }
    return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_reset_gs(RrvPcsx2GsBridge* p,char* e,u32 n)
{
	if (!valid(p,e,n)) return 0;
	#ifdef PS2X_UN5_DEKO
    if(fgEnabled&&deko)GSDeviceDK::GetInstance()->FGReset();
#endif
    if((fgEnabled||realPaced)&&vulkan)GSDeviceVK::GetInstance()->FGReset();
    g_gs_renderer->Reset(false); return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_readback(RrvPcsx2GsBridge* p,u64* csr,u64* sig,char* e,u32 n)
{
	if (!valid(p,e,n) || !csr || !sig) return 0;
	std::memcpy(csr,&privileged.CSR,8); std::memcpy(sig,&privileged.SIGLBLID,8); return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_read_local_memory(RrvPcsx2GsBridge* p,u8* dst,u32 count,u64 b,u64 pos,u64 reg,char* e,u32 n)
{
	if (!valid(p,e,n)) return 0;
    if (!g_gs_renderer->BridgeReadLocal(dst,count,b,pos,reg))
    { p->readbackFailures++; err(e,n,"invalid or inactive local-to-host transfer"); return 0; }
	p->readbacks++; return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_snapshot_local_memory(RrvPcsx2GsBridge* p,u8* dst,u32 count,char* e,u32 n)
{
	if (!valid(p,e,n) || !dst || count!=memoryBytes) { err(e,n,"VRAM image must be exactly 4 MiB"); return 0; }
	g_gs_renderer->BridgeSnapshotLocal(dst); p->readbacks++; return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_restore_local_memory(RrvPcsx2GsBridge* p,const u8* src,u32 count,char* e,u32 n)
{
	if (!valid(p,e,n) || !src || count!=memoryBytes) { err(e,n,"VRAM image must be exactly 4 MiB"); return 0; }
	g_gs_renderer->BridgeRestoreLocal(src); return 1;
}
extern "C" int rrv_pcsx2_gs_bridge_snapshot(RrvPcsx2GsBridge* p,RrvPcsx2GsBridgeFrame* frame,char* e,u32 n)
{
	if (!valid(p,e,n) || !frame || frame->struct_size<sizeof(*frame)) return 0;
	u32 w=0,h=0;
	if (!g_gs_renderer->SaveSnapshotToMemory(0,0,false,false,&w,&h,&p->pixels) || !w || !h)
	{ err(e,n,"no GPU snapshot"); return 0; }
	frame->width=w; frame->height=h; frame->stride_bytes=w*4;
	frame->rgba=reinterpret_cast<const u8*>(p->pixels.data()); frame->sequence=p->fields;
	p->readbacks++; return 1;
}

extern "C" bool rrv_pcsx2_gs_bridge_fg_active(){return fgEnabled||realPaced;}
extern "C" void rrv_pcsx2_gs_bridge_fg_stamp(u64 stamp,u64 id){fgStamp=stamp;fgId=id;}
extern "C" void rrv_pcsx2_gs_bridge_fg_pump(){
 if(realPaced&&opened&&vulkan)GSDeviceVK::GetInstance()->RealPacedPump();
 else if(fgEnabled&&opened&&vulkan)GSDeviceVK::GetInstance()->FGPump();
#ifdef PS2X_UN5_DEKO
 if(fgEnabled && opened&&deko)GSDeviceDK::GetInstance()->FGPump();
#endif
}
extern "C" bool ps2x_switch_fg_capture(GSTexture* current,const GSVector4& uv,const GSVector4& rect){
 if(realOnly&&opened&&vulkan){
  if(realPaced){
   auto* d=GSDeviceVK::GetInstance();
   if(d->RealPacedFailed()){d->RealPacedReset();realPaced=false;}
   else if(fgId&&!RealPresentGate::isStale(realNow(),fgStamp)){
    const bool sourceWrite=fgSelectedValid&&fgSelectedBase<fgDrawsByBase.size()&&fgDrawsByBase[fgSelectedBase]>0;
    const bool swapChanged=!realSourceKnown||fgId!=realSourceSwap;
    const bool targetChanged=fgSelectedValid&&(!realSourceKnown||!realSourceValid||fgSelectedBase!=realSourceBase||fgSelectedReq!=realSourceReq||fgSelectedLast!=realSourceLast||sourceWrite);
    const bool candidate=targetChanged||(!fgSelectedValid&&(swapChanged||realSourceValid));
    ++realSourceFields;realSourceTargets+=fgSelectedValid;realSourceNoSwap+=targetChanged&&!swapChanged;realSourceSwapSame+=fgSelectedValid&&swapChanged&&!targetChanged;realSourceCandidates+=candidate;
    realSourceKnown=true;realSourceValid=fgSelectedValid;realSourceBase=fgSelectedBase;realSourceReq=fgSelectedReq;realSourceLast=fgSelectedLast;realSourceSwap=fgId;
    if(realSourceFields%300==1)if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"[source52] target_mode=%d fields=%llu valid=%llu candidates=%llu fresh_without_swap=%llu swap_without_target_change=%llu req=%x base=%x last=%llu\n",int(realTargetSource),(unsigned long long)realSourceFields,(unsigned long long)realSourceTargets,(unsigned long long)realSourceCandidates,(unsigned long long)realSourceNoSwap,(unsigned long long)realSourceSwapSame,fgSelectedReq,fgSelectedBase,(unsigned long long)fgSelectedLast);fclose(f);}
    if(realTargetSource&&candidate)++realSourceSeq;
    // Unchanged target does not enqueue a new image. Pump remains active.
    if(realTargetSource&&!candidate){if(d->BeginPresent(true)==GSDevice::PresentResult::DeviceLost){realPaced=false;return false;}return true;}
    const u64 sourceId=realTargetSource?realSourceSeq:fgId;
    static const bool low=[](){struct stat m{};return stat("sdmc:/switch/Shinobi/vk-pace-lowlatency",&m)==0;}();
    if(d->RealPacedCapture(current,uv,rect,sourceId,fgStamp,low))return true;
    if(d->RealPacedFailed())realPaced=false;
    d->RealPacedReset();
   }else d->RealPacedReset();
  }
  if(realSkip()){
   // Match the normal skipped-field path: close any active GS render pass
   // and do not acquire a swapchain image.
   if(GSDeviceVK::GetInstance()->BeginPresent(true)==GSDevice::PresentResult::DeviceLost){
    realBypassGateOnce=true;return false;
   }
   return true;
  }
  const u64 before=g_un5_presents;
  const bool handled=GSDeviceVK::GetInstance()->RealPresent(current,uv,rect);
  if(useRealGate48)realGate48.finish(handled&&g_un5_presents!=before);
  else if(useRealGate47)realGate47.finish(handled&&g_un5_presents!=before);
  if(handled)return true;
  ++realFallback;realBypassGateOnce=true;return false;
 }
 if(fgEnabled&&opened&&vulkan){
  auto* device=GSDeviceVK::GetInstance();
  // Direct GS target writes are a better source candidate than repeated
  // VBlank/guest-swap IDs. Fall back to swap identity if target unavailable.
  const bool writes=fgSelectedValid&&fgSelectedBase<fgDrawsByBase.size()&&fgDrawsByBase[fgSelectedBase]>0;
  const bool changedTarget=fgSelectedValid&&(!fgVKHadSelected||fgSelectedBase!=fgVKLastBase||fgSelectedLast!=fgVKLastSelected);
  const bool candidate=VKFGLiveness::sourceChanged(writes,changedTarget,fgId!=fgVKLastSwap);
  fgVKHadSelected=fgSelectedValid;fgVKLastBase=fgSelectedBase;fgVKLastSelected=fgSelectedLast;fgVKLastSwap=fgId;
  if(device->FGCapture(current,uv,rect,fgStamp,fgField,candidate,fgSourceOnly))return true;
  if(device->FGFailed()){
   fgEnabled=false;g_shinobi_fg_source_probe=false;fgVKJustDisabled=true;
   device->FGReset();realOnly=true;realBypassGateOnce=true;realGate={};realGate41={};realGate47={};realGate48={};legacyGate=pacedGate=fifoGate=false;capPresentation=fgSavedCap;
   device->SetVSyncMode(GSVSyncMode::Disabled,false);
   if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"[vkfg] disabled; native original present restored\n");fclose(f);}
  }
  return false;
 }

#ifdef PS2X_UN5_DEKO
 if(fgEnabled && opened&&deko){
  auto* device=GSDeviceDK::GetInstance();
  const GSDeviceDK::FGSource source{fgStamp,fgAllFields?fgField:fgId,fgId,fgField,fgDisp1,fgDisp2,fgParity,fgSourceOnly};
  if(device->FGCapture(current,uv,rect,source))return true;
  if(device->FGFailed()){fgEnabled=false;legacyGate=true;device->SetVSyncMode(GSVSyncMode::FIFO,true);}
 }
#endif
 return false;
}
bool ps2x_switch_fg_capture_bridge(GSTexture* t,const GSVector4& uv,const GSVector4& rect){return ps2x_switch_fg_capture(t,uv,rect);}

bool ps2x_switch_fg_active_bridge(){return fgEnabled||realOnly;}

extern "C" u64 rrv_pcsx2_gs_bridge_fg_deadline(){
 if(realPaced&&opened&&vulkan)return GSDeviceVK::GetInstance()->RealPacedDeadline();
 if(fgEnabled&&opened&&vulkan)return GSDeviceVK::GetInstance()->FGDeadline();
#ifdef PS2X_UN5_DEKO
 if(fgEnabled&&opened&&deko)return GSDeviceDK::GetInstance()->FGDeadline();
#endif
 return 0;
}

void ps2x_switch_fg_probe_pre_bridge(GSTexture* texture){
#ifdef PS2X_UN5_DEKO
 if(fgEnabled&&opened&&deko&&texture){const GSDeviceDK::FGSource source{fgStamp,fgField,fgId,fgField,fgDisp1,fgDisp2,fgParity,fgSourceOnly};GSDeviceDK::GetInstance()->FGProbeCapture(texture,source,0);}
#endif
}

void ps2x_switch_fg_probe_selected_bridge(GSTexture* texture,const GSVector4& uv){
#ifdef PS2X_UN5_DEKO
 if(fgEnabled&&opened&&deko&&texture){const GSDeviceDK::FGSource source{fgStamp,fgField,fgId,fgField,fgDisp1,fgDisp2,fgParity,fgSourceOnly};GSDeviceDK::GetInstance()->FGProbeCapture(texture,source,2,uv);}
#endif
}

void ps2x_switch_fg_note_draw(u32 bp){if(bp<fgDrawsByBase.size())++fgDrawsByBase[bp];++fgTotalDraws;}
void ps2x_switch_fg_note_output(u32 req,u32 bp,u32 age,u64 last){fgSelectedValid=true;fgSelectedReq=req;fgSelectedBase=bp;fgSelectedAge=age;fgSelectedLast=last;}
