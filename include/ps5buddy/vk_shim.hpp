#pragma once

namespace ps5buddy {

// Installs the PS5 prospero-win Mesa RADV Vulkan IAT shim on a dynamically loaded DLL
// (e.g. speech.dll or ggml-vulkan.dll). Filters VK_KHR_internally_synchronized_queues and
// zeroes VkDeviceQueueInfo2 padding so Wine's win32u device_find_queue() resolves queues cleanly.
// Safe no-op on non-Windows platforms.
bool install_ps5_vkshim(void* module_handle, const char* module_label = "vulkan");

} // namespace ps5buddy
