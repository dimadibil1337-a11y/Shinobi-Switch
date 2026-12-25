#pragma once
#include <cstdint>
// The acquired swapchain image, not the command-buffer/acquire ring, owns
// the present-wait/render-finished semaphore. The wait on image-available
// in the submission orders it after the previous present of that image.
namespace PresentSemaphore53 {
constexpr uint32_t slot(uint32_t image) { return image; }
constexpr bool supports(uint32_t images,uint32_t slots) { return images>0&&images<=slots; }
}
