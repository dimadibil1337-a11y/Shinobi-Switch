#pragma once
#include <vulkan/vulkan.h>
namespace vu35 {bool gpuOpen(VkDevice,VkPhysicalDevice,uint32_t) noexcept;void gpuPump() noexcept;void gpuClose() noexcept;}
