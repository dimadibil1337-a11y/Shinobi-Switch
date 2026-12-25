#include <vulkan/vulkan.h>
#include "present_semaphore53.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include <chrono>
#include <thread>
#define CK(x) do{VkResult e=(x);if(e!=VK_SUCCESS){fprintf(stderr,"%s: %d line %d\n",#x,e,__LINE__);std::exit(1);}}while(0)
static unsigned validation_errors=0;
static VKAPI_ATTR VkBool32 VKAPI_CALL debugcb(VkDebugUtilsMessageSeverityFlagBitsEXT s,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* d,void*){
 if(s&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT){++validation_errors;fprintf(stderr,"validation: %s\n",d->pMessage);}return VK_FALSE;
}
static void model(){
 // At acquire(image), the previous presentation wait for that image is
 // guaranteed complete once the acquired semaphore is waited on. Other
 // images' previous present waits are not implicitly known complete.
 std::mt19937 rng(0x53);uint64_t bad=0,tested=0;
 for(unsigned seed=0;seed<1000;seed++){
  std::array<int,3> pending{-1,-1,-1};
  for(unsigned f=0;f<1200;f++){
   unsigned image=rng()%3,old=f%4;pending[image]=-1;
   for(unsigned j=0;j<3;j++)if(pending[j]==(int)old){++bad;break;}
   pending[image]=old;tested++;
  }
 }
 for(unsigned seed=0;seed<1000;seed++){
  std::array<int,3> pending{-1,-1,-1};
  for(unsigned f=0;f<1200;f++){
   unsigned image=rng()%3;pending[image]=-1;
   for(int v:pending)assert(v!=(int)image);
   pending[image]=PresentSemaphore53::slot(image);
  }
 }
 printf("model %llu acquisitions, old ring reuses possibly pending signal %llu; per-image 0\n",(unsigned long long)tested,(unsigned long long)bad);
}
static uint8_t cval(unsigned f,unsigned c){return uint8_t((f*(c==0?17:c==1?31:47)+c*53+19)%256);}
struct Frame {VkCommandBuffer cmd{};VkFence fence{};VkBuffer buf{};VkDeviceMemory mem{};void* mapped{};int expected=-1;};
int main(){
 model();
 std::vector<const char*> extensions={VK_KHR_SURFACE_EXTENSION_NAME,VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME,VK_EXT_DEBUG_UTILS_EXTENSION_NAME};
 uint32_t nn=0;CK(vkEnumerateInstanceLayerProperties(&nn,nullptr));std::vector<VkLayerProperties> layers(nn);CK(vkEnumerateInstanceLayerProperties(&nn,layers.data()));bool val=std::any_of(layers.begin(),layers.end(),[](auto&x){return strcmp(x.layerName,"VK_LAYER_KHRONOS_validation")==0;});
 printf("validation layer available=%d\n",int(val));
 const char* layer="VK_LAYER_KHRONOS_validation";
 VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.pApplicationName="Shinobi WSI sync regression";ai.apiVersion=VK_API_VERSION_1_2;
 VkDebugUtilsMessengerCreateInfoEXT di{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};di.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;di.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;di.pfnUserCallback=debugcb;
 VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&ai;ci.enabledExtensionCount=extensions.size();ci.ppEnabledExtensionNames=extensions.data();ci.enabledLayerCount=val?1:0;ci.ppEnabledLayerNames=val?&layer:nullptr;ci.pNext=val?&di:nullptr;
 VkInstance inst;CK(vkCreateInstance(&ci,nullptr,&inst));
 VkDebugUtilsMessengerEXT dbg{};auto createDbg=(PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(inst,"vkCreateDebugUtilsMessengerEXT");auto destroyDbg=(PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(inst,"vkDestroyDebugUtilsMessengerEXT");if(val&&createDbg)CK(createDbg(inst,&di,nullptr,&dbg));
 auto makeSurface=(PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(inst,"vkCreateHeadlessSurfaceEXT");
 VkHeadlessSurfaceCreateInfoEXT sci{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};VkSurfaceKHR surface;CK(makeSurface(inst,&sci,nullptr,&surface));
 CK(vkEnumeratePhysicalDevices(inst,&nn,nullptr));assert(nn);std::vector<VkPhysicalDevice> phys(nn);CK(vkEnumeratePhysicalDevices(inst,&nn,phys.data()));VkPhysicalDevice pd=phys[0];VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(pd,&props);
 vkGetPhysicalDeviceQueueFamilyProperties(pd,&nn,nullptr);std::vector<VkQueueFamilyProperties> qp(nn);vkGetPhysicalDeviceQueueFamilyProperties(pd,&nn,qp.data());uint32_t fam=UINT32_MAX;for(unsigned i=0;i<nn;i++){VkBool32 supports=0;CK(vkGetPhysicalDeviceSurfaceSupportKHR(pd,i,surface,&supports));if(supports&&(qp[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)){fam=i;break;}}assert(fam!=UINT32_MAX);
 float priority=1;VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qci.queueFamilyIndex=fam;qci.queueCount=1;qci.pQueuePriorities=&priority;const char* dext=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
 VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qci;dc.enabledExtensionCount=1;dc.ppEnabledExtensionNames=&dext;VkDevice dev;CK(vkCreateDevice(pd,&dc,nullptr,&dev));VkQueue q;vkGetDeviceQueue(dev,fam,0,&q);
 VkSurfaceCapabilitiesKHR caps{};CK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd,surface,&caps));assert((caps.supportedUsageFlags&(VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT))==(VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT));
 CK(vkGetPhysicalDeviceSurfaceFormatsKHR(pd,surface,&nn,nullptr));std::vector<VkSurfaceFormatKHR> fmt(nn);CK(vkGetPhysicalDeviceSurfaceFormatsKHR(pd,surface,&nn,fmt.data()));auto ff=std::find_if(fmt.begin(),fmt.end(),[](auto& x){return x.format==VK_FORMAT_B8G8R8A8_UNORM||x.format==VK_FORMAT_R8G8B8A8_UNORM;});assert(ff!=fmt.end());bool bgra=ff->format==VK_FORMAT_B8G8R8A8_UNORM;
 CK(vkGetPhysicalDeviceSurfacePresentModesKHR(pd,surface,&nn,nullptr));std::vector<VkPresentModeKHR> modes(nn);CK(vkGetPhysicalDeviceSurfacePresentModesKHR(pd,surface,&nn,modes.data()));
 VkExtent2D extent=caps.currentExtent.width!=UINT32_MAX?caps.currentExtent:VkExtent2D{std::clamp(64u,caps.minImageExtent.width,caps.maxImageExtent.width),std::clamp(64u,caps.minImageExtent.height,caps.maxImageExtent.height)};
 VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pc.queueFamilyIndex=fam;pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;VkCommandPool pool;CK(vkCreateCommandPool(dev,&pc,nullptr,&pool));
 const unsigned N=600; const VkDeviceSize bs=extent.width*extent.height*4ull;
 VkSemaphoreCreateInfo se{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fc.flags=VK_FENCE_CREATE_SIGNALED_BIT;
 for(auto mode:{VK_PRESENT_MODE_IMMEDIATE_KHR,VK_PRESENT_MODE_FIFO_KHR}){
  if(std::find(modes.begin(),modes.end(),mode)==modes.end())continue;
  VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};sc.surface=surface;sc.minImageCount=std::max(3u,caps.minImageCount);if(caps.maxImageCount)sc.minImageCount=std::min(sc.minImageCount,caps.maxImageCount);sc.imageFormat=ff->format;sc.imageColorSpace=ff->colorSpace;sc.imageExtent=extent;sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;sc.preTransform=caps.currentTransform;sc.compositeAlpha=(VkCompositeAlphaFlagBitsKHR)(caps.supportedCompositeAlpha&-(int)caps.supportedCompositeAlpha);sc.presentMode=mode;sc.clipped=VK_TRUE;VkSwapchainKHR swap;CK(vkCreateSwapchainKHR(dev,&sc,nullptr,&swap));CK(vkGetSwapchainImagesKHR(dev,swap,&nn,nullptr));assert(PresentSemaphore53::supports(nn,4));std::vector<VkImage> images(nn);CK(vkGetSwapchainImagesKHR(dev,swap,&nn,images.data()));std::array<VkSemaphore,4> available{},finished{};for(unsigned i=0;i<4;i++){CK(vkCreateSemaphore(dev,&se,nullptr,&available[i]));CK(vkCreateSemaphore(dev,&se,nullptr,&finished[i]));}
  std::array<Frame,3> frames{};VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=3;std::array<VkCommandBuffer,3> cmds;CK(vkAllocateCommandBuffers(dev,&ca,cmds.data()));
  for(unsigned i=0;i<3;i++){auto& f=frames[i];f.cmd=cmds[i];CK(vkCreateFence(dev,&fc,nullptr,&f.fence));VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bc.size=bs;bc.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;bc.sharingMode=VK_SHARING_MODE_EXCLUSIVE;CK(vkCreateBuffer(dev,&bc,nullptr,&f.buf));VkMemoryRequirements mr;vkGetBufferMemoryRequirements(dev,f.buf,&mr);uint32_t mi=UINT32_MAX;for(unsigned j=0;j<mp.memoryTypeCount;j++){const auto flags=mp.memoryTypes[j].propertyFlags;if((mr.memoryTypeBits&(1u<<j))&&((flags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))){mi=j;break;}}assert(mi!=UINT32_MAX);VkMemoryAllocateInfo ba{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ba.allocationSize=mr.size;ba.memoryTypeIndex=mi;CK(vkAllocateMemory(dev,&ba,nullptr,&f.mem));CK(vkBindBufferMemory(dev,f.buf,f.mem,0));CK(vkMapMemory(dev,f.mem,0,bs,0,&f.mapped));}
  uint64_t checked=0;std::array<unsigned,4> acquisitions{};unsigned busy=0;auto begin=std::chrono::steady_clock::now();
  auto verify=[&](Frame& f){if(f.expected<0)return;const auto* p=(const uint8_t*)f.mapped;for(size_t n=0;n<bs;n+=4){assert(p[n+(bgra?2:0)]==cval(f.expected,0));assert(p[n+1]==cval(f.expected,1));assert(p[n+(bgra?0:2)]==cval(f.expected,2));assert(p[n+3]==255);}checked++;f.expected=-1;};
  for(unsigned i=0;i<N;i++){auto& f=frames[i%3];CK(vkWaitForFences(dev,1,&f.fence,VK_TRUE,UINT64_MAX));verify(f);CK(vkResetFences(dev,1,&f.fence));unsigned image=0;VkResult ar;do{ar=vkAcquireNextImageKHR(dev,swap,1000000,available[i%4],VK_NULL_HANDLE,&image);busy+=ar==VK_TIMEOUT||ar==VK_NOT_READY;}while(ar==VK_TIMEOUT||ar==VK_NOT_READY);assert(ar==VK_SUCCESS||ar==VK_SUBOPTIMAL_KHR);assert(image<nn);++acquisitions[image];
   CK(vkResetCommandBuffer(f.cmd,0));VkCommandBufferBeginInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(f.cmd,&cb));
   VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};ib.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;ib.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;ib.srcQueueFamilyIndex=ib.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;ib.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;ib.image=images[image];ib.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};vkCmdPipelineBarrier(f.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&ib);
   VkClearColorValue clr{{cval(i,0)/255.f,cval(i,1)/255.f,cval(i,2)/255.f,1.f}};vkCmdClearColorImage(f.cmd,images[image],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&clr,1,&ib.subresourceRange);
   ib.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;ib.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;ib.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;ib.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;vkCmdPipelineBarrier(f.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&ib);
   VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={extent.width,extent.height,1};vkCmdCopyImageToBuffer(f.cmd,images[image],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,f.buf,1,&copy);
   ib.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;ib.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;ib.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;ib.dstAccessMask=0;VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};bb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;bb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;bb.srcQueueFamilyIndex=bb.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;bb.buffer=f.buf;bb.size=bs;vkCmdPipelineBarrier(f.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,1,&bb,1,&ib);
   CK(vkEndCommandBuffer(f.cmd));VkPipelineStageFlags stage=VK_PIPELINE_STAGE_TRANSFER_BIT;VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.waitSemaphoreCount=1;si.pWaitSemaphores=&available[i%4];si.pWaitDstStageMask=&stage;si.commandBufferCount=1;si.pCommandBuffers=&f.cmd;si.signalSemaphoreCount=1;si.pSignalSemaphores=&finished[PresentSemaphore53::slot(image)];CK(vkQueueSubmit(q,1,&si,f.fence));f.expected=i;
   VkPresentInfoKHR ppi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};ppi.waitSemaphoreCount=1;ppi.pWaitSemaphores=&finished[PresentSemaphore53::slot(image)];ppi.swapchainCount=1;ppi.pSwapchains=&swap;ppi.pImageIndices=&image;auto pr=vkQueuePresentKHR(q,&ppi);assert(pr==VK_SUCCESS||pr==VK_SUBOPTIMAL_KHR);
  }
  CK(vkDeviceWaitIdle(dev));for(auto&f:frames){verify(f);vkUnmapMemory(dev,f.mem);vkDestroyBuffer(dev,f.buf,nullptr);vkFreeMemory(dev,f.mem,nullptr);vkDestroyFence(dev,f.fence,nullptr);}vkFreeCommandBuffers(dev,pool,3,cmds.data());for(auto s:available)vkDestroySemaphore(dev,s,nullptr);for(auto s:finished)vkDestroySemaphore(dev,s,nullptr);vkDestroySwapchainKHR(dev,swap,nullptr);assert(checked==N);printf("real Vulkan %s mode=%u images=%u acquired=%u,%u,%u,%u verified GPU RGB=%llu frames busy=%u elapsed_ms=%.2f validation=%u\n",props.deviceName,(unsigned)mode,nn,acquisitions[0],acquisitions[1],acquisitions[2],acquisitions[3],(unsigned long long)checked,busy,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count(),validation_errors);
 }
 vkDestroyCommandPool(dev,pool,nullptr);vkDestroyDevice(dev,nullptr);vkDestroySurfaceKHR(inst,surface,nullptr);if(dbg)destroyDbg(inst,dbg,nullptr);vkDestroyInstance(inst,nullptr);return validation_errors?1:0;
}
