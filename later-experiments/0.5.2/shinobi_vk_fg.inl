// Optional standalone Horizon frame generation; all GPU work on GS owner thread.
#include "shinobi_vk_fg_shaders.h"
#include "real_pace49.h"
#include <sys/stat.h>
#include "scene_probe52.h"
#include "shinobi_vk_fg_timeline.h"
#include "shinobi_vk_fg_liveness.h"
namespace {
using VKFGClock=std::chrono::steady_clock;
u64 VKFGNow(){return u64(std::chrono::duration_cast<std::chrono::nanoseconds>(VKFGClock::now().time_since_epoch()).count());}
struct VKFGState {
 std::array<std::unique_ptr<GSTextureVK>,VKFGTimeline::cap> images{};
 std::unique_ptr<GSTextureVK> forward,reverse,warp;
 std::array<GSVector4,VKFGTimeline::cap> uv{},rect{};
 std::array<u64,VKFGTimeline::cap> stamps{};
 VKFGTimeline timeline{};
 VkDescriptorSetLayout set=VK_NULL_HANDLE;
 VkPipelineLayout layout=VK_NULL_HANDLE;
 VkPipeline motion=VK_NULL_HANDLE,interpolate=VK_NULL_HANDLE;
 u64 flowA=0,flowB=0,lastLog=0,accepted=0,unchanged=0,lastSubmit=0,lastCaptureWall=0;
 u64 watchdogs=0,historyResets=0,baselineAttempts=0,failedPresents=0;
 unsigned consecutiveFailures=0;
 VKFGLiveness::PresentLease lease{};

 bool pendingGPU=false;
 bool failed=false,sourceOnly=false;
} vkfg;
struct RealPaceResources49 {
 RealPace49 queue;
 std::array<std::unique_ptr<GSTextureVK>,RealPace49::cap> image{};
 std::array<GSVector4,RealPace49::cap> uv{},rect{};
 struct ProbeSlot {std::unique_ptr<GSDownloadTextureVK> download;u64 fence=0,serial=0,time=0,id=0;unsigned stream=0;bool accepted=false;};
 std::unique_ptr<GSTextureVK> probeImage;
 std::array<ProbeSlot,8> probe{};
 std::array<SceneProbe52,2> stats{};
 u64 probeSerial=0,probeLastLog=0;
 uint64_t lastLog=0;unsigned consecutive=0;bool failed=false,probeFailed=false;
} realPace49;
}
extern "C" void ps2x_switch_fg_diag(u64,u64,u64,u64,u64,u64,u64,u64,u32);

bool GSDeviceVK::FGFailed() const {return vkfg.failed;}
u64 GSDeviceVK::FGDeadline() const {return !vkfg.failed&&vkfg.timeline.n?std::max(vkfg.timeline.next,vkfg.lease.next):0;}
bool GSDeviceVK::FGSkipBaselinePresent(){
 const bool allow=vkfg.lease.allow(VKFGNow());
 if(allow)++vkfg.baselineAttempts;
 return !allow;
}
void GSDeviceVK::FGForgetHistory(const char* reason){
 auto& t=vkfg.timeline;
 if(t.n){
  ++vkfg.historyResets;
  if(vkfg.historyResets<=16||vkfg.historyResets%128==0)vk_hos_log("[vkfg] history reset #%llu reason=%s",(unsigned long long)vkfg.historyResets,reason);
  for(int i=0;i<t.n;i++)if(!t.q[i].used)++t.dropped;
 }
 // Preserve cumulative counters and the shared presentation lease across
 // loading/geometry discontinuities. Only source identity/history is reset.
 VKFGTimeline next{};
 next.real=t.real;next.warp=t.warp;next.repeat=t.repeat;next.dropped=t.dropped;
 next.duplicate=t.duplicate;next.late=t.late;next.missed=t.missed;next.evicted=t.evicted;
 t=next;vkfg.flowA=vkfg.flowB=0;vkfg.lastCaptureWall=0;
}
void GSDeviceVK::FGReset(){
 RealPacedReset();
 // Texture destructors defer image/framebuffer release to the current fence.
 // Never wait per frame or overwrite a texture without Vulkan layout barriers.
 if(vkfg.images[0]||vkfg.forward||vkfg.reverse||vkfg.warp)EndRenderPass();
 for(auto& img:vkfg.images)img.reset();
 vkfg.forward.reset();vkfg.reverse.reset();vkfg.warp.reset();
 FGForgetHistory("resource resize/reset");vkfg.pendingGPU=false;vkfg.failed=false;
}
void GSDeviceVK::FGDestroyPipelines(){
 // Called only after queue idle, or after failed construction with no use.
 if(vkfg.motion)vkDestroyPipeline(m_device,vkfg.motion,nullptr);
 if(vkfg.interpolate)vkDestroyPipeline(m_device,vkfg.interpolate,nullptr);
 if(vkfg.layout)vkDestroyPipelineLayout(m_device,vkfg.layout,nullptr);
 if(vkfg.set)vkDestroyDescriptorSetLayout(m_device,vkfg.set,nullptr);
 vkfg.motion=vkfg.interpolate=VK_NULL_HANDLE;vkfg.layout=VK_NULL_HANDLE;vkfg.set=VK_NULL_HANDLE;
}
bool GSDeviceVK::FGCreatePipelines(){
 if(vkfg.motion&&vkfg.interpolate)return true;
 Vulkan::DescriptorSetLayoutBuilder ds;
 ds.SetPushFlag();
 for(u32 i=0;i<4;i++)ds.AddBinding(i,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT);
 vkfg.set=ds.Create(m_device);if(!vkfg.set)return false;
 Vulkan::PipelineLayoutBuilder pl;pl.AddDescriptorSet(vkfg.set);pl.AddPushConstants(VK_SHADER_STAGE_FRAGMENT_BIT,0,16);
 vkfg.layout=pl.Create(m_device);if(!vkfg.layout){FGDestroyPipelines();return false;}
 VkShaderModule vs=g_vulkan_shader_cache->GetVertexShader(ShinobiVKFGShaders::fullscreen);
 VkShaderModule motion=g_vulkan_shader_cache->GetFragmentShader(ShinobiVKFGShaders::motion);
 VkShaderModule warp=g_vulkan_shader_cache->GetFragmentShader(ShinobiVKFGShaders::warp);
 if(vs&&motion&&warp){
  Vulkan::GraphicsPipelineBuilder pb;
  pb.SetPipelineLayout(vkfg.layout);pb.SetRenderPass(m_utility_color_render_pass_discard,0);
  pb.SetPrimitiveTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
  pb.SetDynamicViewportAndScissorState();pb.SetNoCullRasterizationState();
  pb.SetNoBlendingState();pb.SetNoDepthTestState();pb.SetNoStencilState();pb.SetVertexShader(vs);
  pb.SetFragmentShader(motion);vkfg.motion=pb.Create(m_device,g_vulkan_shader_cache->GetPipelineCache(true),false);
  pb.SetFragmentShader(warp);vkfg.interpolate=pb.Create(m_device,g_vulkan_shader_cache->GetPipelineCache(true),false);
 }
 if(vs)vkDestroyShaderModule(m_device,vs,nullptr);
 if(motion)vkDestroyShaderModule(m_device,motion,nullptr);
 if(warp)vkDestroyShaderModule(m_device,warp,nullptr);
 if(!vkfg.motion||!vkfg.interpolate){FGDestroyPipelines();return false;}
 vk_hos_log("[vkfg] GPU motion and warp pipelines ready; timeline delay_ms=50 cap_hz=60");
 return true;
}
bool GSDeviceVK::FGPass(VkPipeline pipeline,GSTextureVK* dst,GSTextureVK* a,GSTextureVK* b,GSTextureVK* c,GSTextureVK* d,float alpha){
 if(!pipeline||!dst||!a||!b||dst==a||dst==b||dst==c||dst==d)return false;
 EndRenderPass();
 std::array<GSTextureVK*,4> src{a,b,c?c:a,d?d:b};
 for(auto* t:src){if(!t)return false;t->CommitClear();t->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);t->SetUseFenceCounter(GetCurrentFenceCounter());}
 dst->TransitionToLayout(GSTextureVK::Layout::ColorAttachment);
 const GSVector4i area(0,0,dst->GetWidth(),dst->GetHeight());
 OMSetRenderTargets(dst,nullptr,area);
 if(!m_current_framebuffer||!m_utility_color_render_pass_discard)return false;
 BeginRenderPass(m_utility_color_render_pass_discard,area);
 const auto cmd=GetCurrentCommandBuffer();
 const VkViewport vp{0,0,float(dst->GetWidth()),float(dst->GetHeight()),0,1};
 const VkRect2D sc{{0,0},{u32(dst->GetWidth()),u32(dst->GetHeight())}};
 vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&sc);
 vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
 Vulkan::DescriptorSetUpdateBuilder update;
 for(u32 i=0;i<4;i++)update.AddCombinedImageSamplerDescriptorWrite(VK_NULL_HANDLE,i,src[i]->GetView(),m_point_sampler,src[i]->GetVkLayout());
 update.PushUpdate(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,vkfg.layout,0,false);
 const float params[4]{alpha,0,0,0};
 vkCmdPushConstants(cmd,vkfg.layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(params),params);
 vkCmdDraw(cmd,3,1,0,0);
 dst->SetState(GSTexture::State::Dirty);dst->SetUseFenceCounter(GetCurrentFenceCounter());
 EndRenderPass();
 dst->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);
 // Direct pipeline/descriptor commands bypass PCSX2 state cache.
 InvalidateCachedState();
 return true;
}
// Real-only path: sample the merge surface using the same proven copy
// graphics pipeline as the successful source-only FG test. One owned
// texture, no motion shader, history, interpolation, or held-frame pump.
bool GSDeviceVK::RealPresent(GSTexture* current,const GSVector4& uv,const GSVector4& rect){
 if(!current||current->GetFormat()!=GSTexture::Format::Color)return false;
 const int w=current->GetWidth(),h=current->GetHeight();
 if(w<16||h<16||w>1920||h>1080)return false;
 // The owner-thread merge source is m_current, and BeginPresent itself
 // prepares this texture for sampling; PresentRect marks its use fence.
 // An intermediate COPY is therefore unnecessary for this exact path.
 // Keep the staging route for rollback and any non-current source.
 static const bool forceStaging=[](){
  if(FILE*f=fopen("sdmc:/switch/Shinobi/vk-staged-present","rb")){fclose(f);return true;}
  return false;
 }();
 auto* source=static_cast<GSTextureVK*>(current);
 GSTextureVK* dst=source;
 const bool direct=!forceStaging&&current==m_current;
 EndRenderPass();
 source->CommitClear();
 source->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);
 source->SetUseFenceCounter(GetCurrentFenceCounter());
 static u64 staged=0,presented=0,busy=0,lastLog=0,directCount=0,bytesAvoided=0;
 if(direct){
  if(!directCount)vk_hos_log("[real47] direct merge source, staging copy omitted");
  ++directCount;bytesAvoided+=u64(w)*u64(h)*4;
 }else{
  auto& slot=vkfg.images[0];
  if(slot&&(slot->GetWidth()!=w||slot->GetHeight()!=h)){EndRenderPass();slot.reset();}
  if(!slot){
   slot=GSTextureVK::Create(GSTexture::Usage::RenderTarget,GSTexture::Format::Color,w,h,1);
   if(!slot){vk_hos_log("[real37] source staging allocation failed");return false;}
   vk_hos_log("[real37] source staging %dx%d (one texture, no history)",w,h);
  }
  dst=slot.get();
  DoStretchRect(current,GSVector4(0,0,1,1),dst,GSVector4(0,0,w,h),ShaderConvert::COPY,Nearest);
  EndRenderPass();dst->SetState(GSTexture::State::Dirty);
  dst->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);dst->SetUseFenceCounter(GetCurrentFenceCounter());
  ++staged;
 }
 const auto result=BeginPresent(false);
 if(result==PresentResult::DeviceLost){vk_hos_log("[real37] device lost during original frame present");return false;}
 if(result==PresentResult::OK){
  const u64 before=g_un5_presents;
  PresentRect(dst,uv,nullptr,rect,PresentShader::COPY,0.0f,Biln);
  EndPresent();presented+=g_un5_presents!=before;
 }else ++busy; // no swapchain image ready: hold previous display without submitting a duplicate
 const auto now=VKFGNow();
 if(!lastLog||now-lastLog>=5000000000ull){
  lastLog=now;vk_hos_log("[real37] staged=%llu real_presented=%llu busy=%llu interpolation=0",(unsigned long long)staged,(unsigned long long)presented,(unsigned long long)busy);
  vk_hos_log("[real47-copy] direct=%llu staged=%llu avoided_write_bytes=%llu",(unsigned long long)directCount,(unsigned long long)staged,(unsigned long long)bytesAvoided);
 }
 return true;
}
// Buffered genuine frames, entirely on the existing GS owner thread.
// This optional mode deliberately trades ~2 frames of latency for regularity.
void GSDeviceVK::RealPacedReset(){
 if(realPace49.image[0]||realPace49.probeImage)EndRenderPass();
 RealProbeDrain();
 realPace49.probeImage.reset();
 for(auto& slot:realPace49.probe){slot.download.reset();slot.fence=0;slot.serial=0;}
 for(auto& stats:realPace49.stats){stats.initialized=false;stats.lastMeaningTime=0;}

 for(auto& t:realPace49.image)t.reset();
 realPace49.queue.reset();realPace49.consecutive=0;realPace49.failed=false;
}
void GSDeviceVK::RealProbeDrain(){
 auto& p=realPace49;
 for(;;){
  int oldest=-1;
  for(unsigned i=0;i<p.probe.size();i++)if(p.probe[i].fence&&(oldest<0||p.probe[i].serial<p.probe[oldest].serial))oldest=int(i);
  if(oldest<0)break;
  auto& slot=p.probe[oldest];if(slot.fence>GetCompletedFenceCounter())break;
  if(slot.accepted){slot.download->Flush();const GSVector4i rc(0,0,SceneProbe52::w,SceneProbe52::h);
   if(slot.download->Map(rc)){p.stats[slot.stream].sample(slot.download->GetMapPointer(),slot.download->GetMapPitch(),slot.time);slot.download->Unmap();}
  }
  slot.fence=0;
 }
 const auto now=VKFGNow();
 if(p.probeSerial&&(!p.probeLastLog||now-p.probeLastLog>=5000000000ull)){
  p.probeLastLog=now;
  for(unsigned i=0;i<2;i++){auto& t=p.stats[i];vk_hos_log("[scene52] stream=%s sampled=%llu changed=%llu meaningful=%llu black=%llu skipped=%llu max_meaningful_gap_ms=%.2f",i?"present":"capture",(unsigned long long)t.count,(unsigned long long)t.exact,(unsigned long long)t.meaningful,(unsigned long long)t.black,(unsigned long long)t.skipped,double(t.maxMeaningGap)/1e6);t.maxMeaningGap=0;}
 }
}
int GSDeviceVK::RealProbeRecord(GSTexture* current,unsigned stream,u64 id,u64 time){
 static const bool enabled=[](){struct stat m{};return stat("sdmc:/switch/Shinobi/vk-pixel-probe",&m)==0;}();
 if(!enabled||realPace49.probeFailed||!current||stream>=2)return -1;
 RealProbeDrain();auto& p=realPace49;int index=-1;
 for(unsigned i=0;i<p.probe.size();i++)if(!p.probe[i].fence){index=int(i);break;}
 if(index<0){++p.stats[stream].skipped;return -1;}
 auto& slot=p.probe[index];
 if(!p.probeImage)p.probeImage=GSTextureVK::Create(GSTexture::Usage::RenderTarget,GSTexture::Format::Color,SceneProbe52::w,SceneProbe52::h,1);
 if(!slot.download)slot.download=GSDownloadTextureVK::Create(SceneProbe52::w,SceneProbe52::h,GSTexture::Format::Color);
 if(!p.probeImage||!slot.download){p.probeFailed=true;vk_hos_log("[scene52] optional probe allocation failed; image path unchanged");return -1;}
 EndRenderPass();auto* src=static_cast<GSTextureVK*>(current);
 src->CommitClear();src->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);src->SetUseFenceCounter(GetCurrentFenceCounter());
 auto* dst=p.probeImage.get();
 DoStretchRect(current,GSVector4(0,0,1,1),dst,GSVector4(0,0,SceneProbe52::w,SceneProbe52::h),ShaderConvert::COPY,Biln);
 EndRenderPass();dst->SetState(GSTexture::State::Dirty);dst->SetUseFenceCounter(GetCurrentFenceCounter());
 const GSVector4i rc(0,0,SceneProbe52::w,SceneProbe52::h);
 slot.download->CopyFromTexture(rc,dst,rc,0,true);slot.fence=GetCurrentFenceCounter();slot.serial=++p.probeSerial;slot.stream=stream;slot.id=id;slot.time=time;slot.accepted=stream==0;
 return index;
}
bool GSDeviceVK::RealPacedFailed()const{return realPace49.failed;}
u64 GSDeviceVK::RealPacedDeadline()const{return realPace49.failed?0:realPace49.queue.deadline();}
bool GSDeviceVK::RealPacedCapture(GSTexture* current,const GSVector4& uv,const GSVector4& rect,u64 id,u64 stamp,bool lowLatency){
 if(!current||!id||realPace49.failed||current->GetFormat()!=GSTexture::Format::Color)return false;
 const int w=current->GetWidth(),h=current->GetHeight();
 if(w<16||h<16||w>1920||h>1080)return false;
 auto& p=realPace49;auto& q=p.queue;q.lowLatency=lowLatency;
 if(p.image[0]&&(p.image[0]->GetWidth()!=w||p.image[0]->GetHeight()!=h))RealPacedReset();
 if(!p.image[0]){
  for(auto& t:p.image){t=GSTextureVK::Create(GSTexture::Usage::RenderTarget,GSTexture::Format::Color,w,h,1);if(!t){RealPacedReset();p.failed=true;return false;}}
  vk_hos_log("[pace52] real FIFO 30Hz %dx%d 4 slots, source-aware=%u, no FG",w,h,unsigned(lowLatency));
 }
 int slot=q.reserve(VKFGNow(),id,stamp);
 if(slot<0){EndRenderPass();return true;}
 auto* src=static_cast<GSTextureVK*>(current);auto* dst=p.image[slot].get();
 EndRenderPass();src->CommitClear();src->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);src->SetUseFenceCounter(GetCurrentFenceCounter());
 DoStretchRect(current,GSVector4(0,0,1,1),dst,GSVector4(0,0,w,h),ShaderConvert::COPY,Nearest);
 EndRenderPass();dst->SetState(GSTexture::State::Dirty);dst->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);dst->SetUseFenceCounter(GetCurrentFenceCounter());
 p.uv[slot]=uv;p.rect[slot]=rect;
 RealProbeRecord(dst,0,id,stamp?stamp:VKFGNow());
 return true;
}
void GSDeviceVK::RealPacedPump(){
 auto& p=realPace49;auto& q=p.queue;if(p.failed)return;
 RealProbeDrain();
 const auto now=VKFGNow();int slot=q.due(now);if(slot<0)return;
 auto* src=p.image[slot].get();if(!src){p.failed=true;return;}
 EndRenderPass();src->CommitClear();src->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);src->SetUseFenceCounter(GetCurrentFenceCounter());
 const int probe=RealProbeRecord(src,1,q.ids[slot],now);
 const auto result=BeginPresent(false);bool ok=false;
 if(result==PresentResult::OK){const u64 before=g_un5_presents;PresentRect(src,p.uv[slot],nullptr,p.rect[slot],PresentShader::COPY,0.0f,Biln);EndPresent();ok=g_un5_presents!=before;}
 if(probe>=0)p.probe[probe].accepted=ok;
 q.finish(now,ok,VKFGNow());
 if(ok)p.consecutive=0;else if(++p.consecutive>=8||result==PresentResult::DeviceLost||m_last_submit_failed){vk_hos_log("[pace49] queue failure; restoring direct renderer");p.failed=true;}
 if(!p.lastLog||now-p.lastLog>=5000000000ull){p.lastLog=now;vk_hos_log("[pace49] captured=%llu presented=%llu drop=%llu duplicate=%llu underrun=%llu fail=%llu queued=%u p95_ms=%u over34=%llu over50=%llu max_age_ms=%.2f source_avg_ms=%.2f source_max_ms=%.2f",(unsigned long long)q.captured,(unsigned long long)q.presented,(unsigned long long)q.dropped,(unsigned long long)q.duplicates,(unsigned long long)q.empty,(unsigned long long)q.failed,q.n,q.p95(),(unsigned long long)q.over34,(unsigned long long)q.over50,double(q.maxAge)/1e6,q.sourceN?double(q.sourceTotal)/double(q.sourceN)/1e6:0.0,double(q.sourceMax)/1e6);q.clearWindow();}
}
bool GSDeviceVK::FGCapture(GSTexture* current,const GSVector4& uv,const GSVector4& rect,u64 stamp,u64 id,bool candidate,bool sourceOnly){
 if(vkfg.failed||!current||!stamp||!id)return false;
 const u64 now=VKFGNow();
 if(stamp>now){FGForgetHistory("future source timestamp");return false;}
 const int w=current->GetWidth(),h=current->GetHeight();
 if(w<16||h<16||w>1920||h>1080||current->GetFormat()!=GSTexture::Format::Color){
  FGReset();vkfg.failed=true;vk_hos_log("[vkfg] unsupported input %dx%d",w,h);return false;
 }
 if(vkfg.images[0]&&(vkfg.images[0]->GetWidth()!=w||vkfg.images[0]->GetHeight()!=h))FGReset();
 if(!vkfg.images[0]){
  if(!sourceOnly&&!FGCreatePipelines()){vkfg.failed=true;vk_hos_log("[vkfg] pipeline failure; original present restored");return false;}
  auto make=[&](int x,int y){return GSTextureVK::Create(GSTexture::Usage::RenderTarget,GSTexture::Format::Color,x,y,1);};
  bool ok=true;for(auto& t:vkfg.images){t=make(w,h);ok=ok&&bool(t);}
  if(!sourceOnly){vkfg.forward=make((w+15)/16,(h+15)/16);vkfg.reverse=make((w+15)/16,(h+15)/16);vkfg.warp=make(w,h);ok=ok&&vkfg.forward&&vkfg.reverse&&vkfg.warp;}
  if(!ok){FGReset();vkfg.failed=true;vk_hos_log("[vkfg] allocation failure; original present restored");return false;}
  vk_hos_log("[vkfg] owned source ring %dx%d slots=%d source_only=%u sampled_copy=1",w,h,VKFGTimeline::cap,unsigned(sourceOnly));
  candidate=true;
 }
 vkfg.sourceOnly=sourceOnly;vkfg.pendingGPU=true; // Merge has recorded work even for held fields
 auto same=[](const GSVector4& a,const GSVector4& b){return a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w;};
 bool layoutChanged=false;
 if(vkfg.timeline.n){const int prev=vkfg.timeline.q[vkfg.timeline.n-1].slot;layoutChanged=!same(vkfg.uv[prev],uv)||!same(vkfg.rect[prev],rect);}
 const auto request=VKFGLiveness::decide(now,vkfg.lastCaptureWall,stamp,vkfg.timeline.lastCapture,vkfg.timeline.n!=0,candidate,layoutChanged);
 if(request!=VKFGLiveness::Capture::None){
  if(request==VKFGLiveness::Capture::Rebase){
   if(vkfg.timeline.n&&!layoutChanged){++vkfg.watchdogs;}
   FGForgetHistory(layoutChanged?"source geometry changed":"first source or >=100ms source gap");
  }
  int slot=vkfg.timeline.capture(stamp,id,now);
  if(slot<0){
   // No stale history after a rejected candidate. Retry once with the same
   // real source timestamp; if impossible, ordinary presentation owns field.
   FGForgetHistory("capture rejected; retry real source");
   slot=vkfg.timeline.capture(stamp,id,now);
   if(slot<0)return false;
  }
  if(slot>=0){
   // The actual Horizon A/B isolates the black level image to the common
   // capture/owner path (even with warp disabled). Use the established
   // sampled COPY graphics pipeline as a one-to-one nearest copy, not an
   // extra tiled vkCmdCopyImage transfer. Source remains shader-readable.
   auto* dst=vkfg.images[slot].get();
   DoStretchRect(current,GSVector4(0,0,1,1),dst,GSVector4(0,0,w,h),ShaderConvert::COPY,Nearest);
   EndRenderPass();dst->SetState(GSTexture::State::Dirty);dst->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);

   vkfg.stamps[slot]=stamp;vkfg.uv[slot]=uv;vkfg.rect[slot]=rect;vkfg.lastCaptureWall=now;++vkfg.accepted;
  }
 }else ++vkfg.unchanged;
 FGPump();
 return !vkfg.failed;
}
void GSDeviceVK::FGPump(){
 if(vkfg.failed)return;
 const u64 now=VKFGNow();if(now<vkfg.lease.next)return;auto d=vkfg.timeline.pump(now);
 if(d.kind==VKFGTimeline::None)return;
 auto& t=vkfg.timeline;
 if(d.kind==VKFGTimeline::Warp){
  auto same=[](const GSVector4& a,const GSVector4& b){return a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w;};
  if(vkfg.sourceOnly||!same(vkfg.uv[d.a],vkfg.uv[d.b])||!same(vkfg.rect[d.a],vkfg.rect[d.b])){
   const int preferred=d.alpha<0.5f?d.a:d.b;
   const VKFGTimeline::Frame* pick=nullptr;
   for(int i=0;i<t.n;i++)if(t.q[i].slot==preferred&&t.q[i].stamp>=t.lastOutput){pick=&t.q[i];break;}
   if(!pick)for(int i=0;i<t.n;i++)if(t.q[i].slot==d.b){pick=&t.q[i];break;}
   if(pick)d=t.endpoint(*pick);
  }
 }
 bool success=d.kind==VKFGTimeline::Repeat;
 if(!success){
  if(!vkfg.lease.allow(now))return;
  GSTextureVK* output=vkfg.images[d.b].get();
  if(d.kind==VKFGTimeline::Warp){
   auto* a=vkfg.images[d.a].get();auto* b=vkfg.images[d.b].get();
   if(vkfg.flowA!=vkfg.stamps[d.a]||vkfg.flowB!=vkfg.stamps[d.b]){
    if(!FGPass(vkfg.motion,vkfg.forward.get(),a,b,nullptr,nullptr,0)||!FGPass(vkfg.motion,vkfg.reverse.get(),b,a,nullptr,nullptr,0)){
     vkfg.failed=true;vk_hos_log("[vkfg] flow pass failed");return;
    }
    vkfg.flowA=vkfg.stamps[d.a];vkfg.flowB=vkfg.stamps[d.b];
   }
   if(!FGPass(vkfg.interpolate,vkfg.warp.get(),a,b,vkfg.forward.get(),vkfg.reverse.get(),d.alpha)){vkfg.failed=true;vk_hos_log("[vkfg] warp pass failed");return;}
   output=vkfg.warp.get();
  }
  // PresentRect cannot transition a source inside the swapchain render pass.
  EndRenderPass();output->CommitClear();output->TransitionToLayout(GSTextureVK::Layout::ShaderReadOnly);output->SetUseFenceCounter(GetCurrentFenceCounter());
  if(BeginPresent(false)==PresentResult::OK){
   const u64 before=g_un5_presents;
   PresentRect(output,vkfg.uv[d.b],nullptr,vkfg.rect[d.b],PresentShader::COPY,0.0f,Biln);
   EndPresent();success=g_un5_presents!=before;vkfg.pendingGPU=false;vkfg.lastSubmit=now;
  }
  if(success)vkfg.consecutiveFailures=0;
  else {++vkfg.failedPresents;if(++vkfg.consecutiveFailures>=3){vkfg.failed=true;vk_hos_log("[vkfg] 3 consecutive unsuccessful presents; restore original");}}
  if(m_last_submit_failed){vkfg.failed=true;vk_hos_log("[vkfg] actual Vulkan submit failed");}
 }
 // Avoid indefinitely accumulating merge command buffers when the scene is
 // static and output is held. No swap, no synthetic FPS; submit only actual pending work.
 if(vkfg.pendingGPU && (!vkfg.lastSubmit||now-vkfg.lastSubmit>=100000000ull)){
  EndRenderPass();ExecuteCommandBuffer(false);vkfg.pendingGPU=false;vkfg.lastSubmit=now;
 }
 t.finish(d,success);
 if(!vkfg.lastLog||now-vkfg.lastLog>=5000000000ull){
  vkfg.lastLog=now;ps2x_switch_fg_diag(t.real,t.warp,t.repeat,t.dropped,t.late,t.duplicate,t.missed,t.evicted,0);
  vk_hos_log("[vkfg] source_candidates=%llu no_target_update_fields=%llu real_present=%llu warp_present=%llu held=%llu dropped=%llu missed=%llu watchdog_rebases=%llu history_resets=%llu baseline_attempts=%llu unsuccessful=%llu (cumulative, not unique FPS)",(unsigned long long)vkfg.accepted,(unsigned long long)vkfg.unchanged,(unsigned long long)t.real,(unsigned long long)t.warp,(unsigned long long)t.repeat,(unsigned long long)t.dropped,(unsigned long long)t.missed,(unsigned long long)vkfg.watchdogs,(unsigned long long)vkfg.historyResets,(unsigned long long)vkfg.baselineAttempts,(unsigned long long)vkfg.failedPresents);
 }
}
