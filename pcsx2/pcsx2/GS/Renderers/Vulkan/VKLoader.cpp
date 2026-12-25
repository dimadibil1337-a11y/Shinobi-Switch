// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "GS/Renderers/Vulkan/VKLoader.h"

#include "common/Assertions.h"
#include "common/Console.h"
#include "common/DynamicLibrary.h"
#include "common/Error.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace PS2XVK {

#define VULKAN_MODULE_ENTRY_POINT(name, required) PFN_##name name;
#define VULKAN_INSTANCE_ENTRY_POINT(name, required) PFN_##name name;
#define VULKAN_DEVICE_ENTRY_POINT(name, required) PFN_##name name;
#include "VKEntryPoints.inl"
#undef VULKAN_DEVICE_ENTRY_POINT
#undef VULKAN_INSTANCE_ENTRY_POINT
#undef VULKAN_MODULE_ENTRY_POINT
}

void Vulkan::ResetVulkanLibraryFunctionPointers()
{
#define VULKAN_MODULE_ENTRY_POINT(name, required) name = nullptr;
#define VULKAN_INSTANCE_ENTRY_POINT(name, required) name = nullptr;
#define VULKAN_DEVICE_ENTRY_POINT(name, required) name = nullptr;
#include "VKEntryPoints.inl"
#undef VULKAN_DEVICE_ENTRY_POINT
#undef VULKAN_INSTANCE_ENTRY_POINT
#undef VULKAN_MODULE_ENTRY_POINT
}

#ifdef __SWITCH__
extern "C" PFN_vkVoidFunction switch_vk_gipa(VkInstance,const char*) asm("vkGetInstanceProcAddr");
static bool s_vulkan_loaded=false;
// This loaderless static ICD has no layers. Only provide the exact Vulkan
// zero-layer enumeration semantics if the driver's optional entry is absent.
static VKAPI_ATTR VkResult VKAPI_CALL zeroDeviceLayers(VkPhysicalDevice,u32* count,VkLayerProperties*) {
    if(!count)return VK_ERROR_INITIALIZATION_FAILED;*count=0;return VK_SUCCESS;
}
#else
static DynamicLibrary s_vulkan_library;
#endif

bool Vulkan::IsVulkanLibraryLoaded()
{
	#ifdef __SWITCH__
    return s_vulkan_loaded;
#else
    return s_vulkan_library.IsOpen();
#endif
}

bool Vulkan::LoadVulkanLibrary(Error* error)
{
	#ifdef __SWITCH__
    if(s_vulkan_loaded)return true;
    setenv("NVK_I_WANT_A_BROKEN_VULKAN_DRIVER","1",0);
    bool required_functions_missing=false;
#define VULKAN_MODULE_ENTRY_POINT(name, required) \
    name=reinterpret_cast<PFN_##name>(std::strcmp(#name,"vkGetInstanceProcAddr")==0?reinterpret_cast<PFN_vkVoidFunction>(&switch_vk_gipa):switch_vk_gipa(VK_NULL_HANDLE,#name)); \
    if(!name && required){std::fprintf(stderr,"Vulkan: Missing module entry %s\n",#name);required_functions_missing=true;}
#include "VKEntryPoints.inl"
#undef VULKAN_MODULE_ENTRY_POINT
    if(required_functions_missing){ResetVulkanLibraryFunctionPointers();return false;}
    s_vulkan_loaded=true;return true;
#else
pxAssertRel(!s_vulkan_library.IsOpen(), "Vulkan module is not loaded.");

#ifdef __APPLE__
	// Check if a path to a specific Vulkan library has been specified.
	char* libvulkan_env = getenv("LIBVULKAN_PATH");
	if (libvulkan_env)
		s_vulkan_library.Open(libvulkan_env, error);
	if (!s_vulkan_library.IsOpen() &&
		!s_vulkan_library.Open(DynamicLibrary::GetVersionedFilename("MoltenVK").c_str(), error))
	{
		return false;
	}
#else
	// try versioned first, then unversioned.
	if (!s_vulkan_library.Open(DynamicLibrary::GetVersionedFilename("vulkan", 1).c_str(), error) &&
		!s_vulkan_library.Open(DynamicLibrary::GetVersionedFilename("vulkan").c_str(), error))
	{
		return false;
	}
#endif

	bool required_functions_missing = false;
#define VULKAN_MODULE_ENTRY_POINT(name, required) \
	if (!s_vulkan_library.GetSymbol(#name, &name)) \
	{ \
		ERROR_LOG("Vulkan: Failed to load required module function {}", #name); \
		required_functions_missing = true; \
	}

#include "VKEntryPoints.inl"
#undef VULKAN_MODULE_ENTRY_POINT

	if (required_functions_missing)
	{
		ResetVulkanLibraryFunctionPointers();
		s_vulkan_library.Close();
		return false;
	}

	return true;
#endif
}

void Vulkan::UnloadVulkanLibrary()
{
	ResetVulkanLibraryFunctionPointers();
#ifdef __SWITCH__
    s_vulkan_loaded=false;
#else
	s_vulkan_library.Close();
#endif
}

bool Vulkan::LoadVulkanInstanceFunctions(VkInstance instance)
{
	bool required_functions_missing = false;
	auto LoadFunction = [&required_functions_missing, instance](PFN_vkVoidFunction* func_ptr, const char* name, bool is_required) {
		*func_ptr = vkGetInstanceProcAddr(instance, name);
#ifdef __SWITCH__
        if(!*func_ptr && std::strcmp(name,"vkEnumerateDeviceLayerProperties")==0)
            *func_ptr=reinterpret_cast<PFN_vkVoidFunction>(&zeroDeviceLayers);
#endif
		if (!(*func_ptr) && is_required)
		{
			std::fprintf(stderr, "Vulkan: Failed to load required instance function %s\n", name);
            if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"missing required instance function %s\n",name);fclose(f);}
			required_functions_missing = true;
		}
	};

#define VULKAN_INSTANCE_ENTRY_POINT(name, required) \
	LoadFunction(reinterpret_cast<PFN_vkVoidFunction*>(&name), #name, required);
#include "VKEntryPoints.inl"
#undef VULKAN_INSTANCE_ENTRY_POINT

	return !required_functions_missing;
}

bool Vulkan::LoadVulkanDeviceFunctions(VkDevice device)
{
	bool required_functions_missing = false;
	auto LoadFunction = [&required_functions_missing, device](PFN_vkVoidFunction* func_ptr, const char* name, bool is_required) {
		*func_ptr = vkGetDeviceProcAddr(device, name);
		if (!(*func_ptr) && is_required)
		{
			std::fprintf(stderr, "Vulkan: Failed to load required device function %s\n", name);
            if(FILE*f=fopen("sdmc:/switch/Shinobi/vulkan.log","a")){fprintf(f,"missing required device function %s\n",name);fclose(f);}
			required_functions_missing = true;
		}
	};

#define VULKAN_DEVICE_ENTRY_POINT(name, required) \
	LoadFunction(reinterpret_cast<PFN_vkVoidFunction*>(&name), #name, required);
#include "VKEntryPoints.inl"
#undef VULKAN_DEVICE_ENTRY_POINT

	return !required_functions_missing;
}
