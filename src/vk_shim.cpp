#include "ps5buddy/vk_shim.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ps5buddy {

#if defined(_WIN32)
namespace {

constexpr uint32_t kVkSuccess = 0;
constexpr uint32_t kQueueCreateInternallySyncedBit = 0x00000004u;

struct VkExtensionProperties {
    char extensionName[256];
    uint32_t specVersion;
};
static_assert(sizeof(VkExtensionProperties) == 260, "VkExtensionProperties size");

struct VkDeviceQueueCreateInfo {
    uint32_t sType;
    const void* pNext;
    uint32_t flags;
    uint32_t queueFamilyIndex;
    uint32_t queueCount;
    const float* pQueuePriorities;
};
static_assert(sizeof(VkDeviceQueueCreateInfo) == 40, "VkDeviceQueueCreateInfo size");

struct VkDeviceCreateInfo {
    uint32_t sType;
    const void* pNext;
    uint32_t flags;
    uint32_t queueCreateInfoCount;
    const VkDeviceQueueCreateInfo* pQueueCreateInfos;
    uint32_t enabledLayerCount;
    const char* const* ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char* const* ppEnabledExtensionNames;
    const void* pEnabledFeatures;
};
static_assert(sizeof(VkDeviceCreateInfo) == 72, "VkDeviceCreateInfo size");

struct VkDeviceQueueInfo2 {
    uint32_t sType;
    const void* pNext;
    uint32_t flags;
    uint32_t queueFamilyIndex;
    uint32_t queueIndex;
};
static_assert(sizeof(VkDeviceQueueInfo2) == 32, "VkDeviceQueueInfo2 size");

struct VkSubmitInfo {
    uint32_t sType;
    const void* pNext;
    uint32_t waitSemaphoreCount;
    const uint64_t* pWaitSemaphores;
    const uint32_t* pWaitDstStageMask;
    uint32_t commandBufferCount;
    void* const* pCommandBuffers;
    uint32_t signalSemaphoreCount;
    const uint64_t* pSignalSemaphores;
};
static_assert(sizeof(VkSubmitInfo) == 72, "VkSubmitInfo size");

using PFN_vkVoidFunction = void (*)(void);
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (*)(void*, const char*);
using PFN_vkGetDeviceProcAddr = PFN_vkVoidFunction (*)(void*, const char*);
using PFN_vkEnumerateDeviceExtensionProperties = int32_t (*)(void*, const char*, uint32_t*, VkExtensionProperties*);
using PFN_vkCreateDevice = int32_t (*)(void*, const VkDeviceCreateInfo*, const void*, void**);
using PFN_vkGetDeviceQueue = void (*)(void*, uint32_t, uint32_t, void**);
using PFN_vkGetDeviceQueue2 = void (*)(void*, const VkDeviceQueueInfo2*, void**);
using PFN_vkQueueSubmit = int32_t (*)(void*, uint32_t, const VkSubmitInfo*, uint64_t);

PFN_vkGetInstanceProcAddr g_real_gipa = nullptr;
PFN_vkGetDeviceProcAddr g_real_gdpa = nullptr;
PFN_vkEnumerateDeviceExtensionProperties g_real_enum_dev_exts = nullptr;
PFN_vkCreateDevice g_real_create_device = nullptr;
PFN_vkGetDeviceQueue g_real_get_queue = nullptr;
PFN_vkGetDeviceQueue2 g_real_get_queue2 = nullptr;
PFN_vkQueueSubmit g_real_queue_submit = nullptr;
std::atomic<uint64_t> g_submit_log_count{0};

bool is_blocked_extension(const char* name) {
    return name && std::strcmp(name, "VK_KHR_internally_synchronized_queues") == 0;
}

int32_t shim_vkEnumerateDeviceExtensionProperties(
    void* phys_dev, const char* layer_name, uint32_t* count_out, VkExtensionProperties* props_out) {
    if (!g_real_enum_dev_exts || !count_out) return -1;
    uint32_t raw_count = 0;
    int32_t res = g_real_enum_dev_exts(phys_dev, layer_name, &raw_count, nullptr);
    if (res != static_cast<int32_t>(kVkSuccess)) return res;

    std::vector<VkExtensionProperties> raw(raw_count);
    if (raw_count > 0) {
        res = g_real_enum_dev_exts(phys_dev, layer_name, &raw_count, raw.data());
        if (res < 0) return res;
        raw.resize(raw_count);
    }

    std::vector<VkExtensionProperties> filtered;
    filtered.reserve(raw.size());
    bool stripped = false;
    for (const auto& ext : raw) {
        if (is_blocked_extension(ext.extensionName)) {
            stripped = true;
            continue;
        }
        filtered.push_back(ext);
    }
    if (stripped && !props_out) {
        std::printf("[PS5Buddy][VkShim] Filtered VK_KHR_internally_synchronized_queues (%zu -> %zu exts)\n",
                    raw.size(), filtered.size());
        std::fflush(stdout);
    }

    if (!props_out) {
        *count_out = static_cast<uint32_t>(filtered.size());
        return static_cast<int32_t>(kVkSuccess);
    }
    const uint32_t copy_n = std::min<uint32_t>(*count_out, static_cast<uint32_t>(filtered.size()));
    if (copy_n > 0) {
        std::memcpy(props_out, filtered.data(), copy_n * sizeof(VkExtensionProperties));
    }
    const bool incomplete = (*count_out < filtered.size());
    *count_out = copy_n;
    return incomplete ? 5 /* VK_INCOMPLETE */ : static_cast<int32_t>(kVkSuccess);
}

int32_t shim_vkCreateDevice(
    void* phys_dev, const VkDeviceCreateInfo* create_info, const void* alloc, void** dev_out) {
    if (!g_real_create_device) return -1;
    if (!create_info) return g_real_create_device(phys_dev, create_info, alloc, dev_out);

    VkDeviceCreateInfo patched = *create_info;
    std::vector<VkDeviceQueueCreateInfo> qinfos;
    if (create_info->queueCreateInfoCount > 0 && create_info->pQueueCreateInfos) {
        qinfos.assign(create_info->pQueueCreateInfos,
                      create_info->pQueueCreateInfos + create_info->queueCreateInfoCount);
        for (auto& q : qinfos) {
            if (q.flags & kQueueCreateInternallySyncedBit) {
                std::printf("[PS5Buddy][VkShim] Stripping internally_synchronized flag from queue family %u\n",
                            q.queueFamilyIndex);
                q.flags &= ~kQueueCreateInternallySyncedBit;
            }
            std::printf("[PS5Buddy][VkShim] vkCreateDevice queue: family=%u count=%u flags=0x%x\n",
                        q.queueFamilyIndex, q.queueCount, q.flags);
        }
        patched.pQueueCreateInfos = qinfos.data();
    }

    std::vector<const char*> exts;
    if (create_info->enabledExtensionCount > 0 && create_info->ppEnabledExtensionNames) {
        exts.reserve(create_info->enabledExtensionCount);
        for (uint32_t i = 0; i < create_info->enabledExtensionCount; ++i) {
            const char* e = create_info->ppEnabledExtensionNames[i];
            if (!is_blocked_extension(e)) exts.push_back(e);
        }
        patched.enabledExtensionCount = static_cast<uint32_t>(exts.size());
        patched.ppEnabledExtensionNames = exts.empty() ? nullptr : exts.data();
    }
    std::fflush(stdout);

    const int32_t rc = g_real_create_device(phys_dev, &patched, alloc, dev_out);
    std::printf("[PS5Buddy][VkShim] vkCreateDevice -> rc=%d dev=%p (exts=%u)\n",
                rc, dev_out ? *dev_out : nullptr, patched.enabledExtensionCount);
    std::fflush(stdout);
    return rc;
}

void shim_vkGetDeviceQueue(void* device, uint32_t family, uint32_t index, void** queue_out) {
    if (queue_out) *queue_out = nullptr;
    if (g_real_get_queue) {
        g_real_get_queue(device, family, index, queue_out);
    }
    std::printf("[PS5Buddy][VkShim] vkGetDeviceQueue(fam=%u, idx=%u) -> %p\n",
                family, index, queue_out ? *queue_out : nullptr);
    std::fflush(stdout);
}

void shim_vkGetDeviceQueue2(void* device, const VkDeviceQueueInfo2* info_in, void** queue_out) {
    if (queue_out) *queue_out = nullptr;
    VkDeviceQueueInfo2 clean{};
    std::memset(&clean, 0, sizeof(clean));
    if (info_in) {
        clean.sType = info_in->sType;
        clean.pNext = info_in->pNext;
        clean.flags = info_in->flags & ~kQueueCreateInternallySyncedBit;
        clean.queueFamilyIndex = info_in->queueFamilyIndex;
        clean.queueIndex = info_in->queueIndex;
    }
    if (g_real_get_queue2) {
        g_real_get_queue2(device, &clean, queue_out);
    }
    if (queue_out && !*queue_out && g_real_get_queue) {
        std::printf("[PS5Buddy][VkShim] vkGetDeviceQueue2 returned NULL; falling back to vkGetDeviceQueue(fam=%u, idx=%u)\n",
                    clean.queueFamilyIndex, clean.queueIndex);
        g_real_get_queue(device, clean.queueFamilyIndex, clean.queueIndex, queue_out);
    }
    std::printf("[PS5Buddy][VkShim] vkGetDeviceQueue2(fam=%u, idx=%u, flags=0x%x) -> %p\n",
                clean.queueFamilyIndex, clean.queueIndex, clean.flags, queue_out ? *queue_out : nullptr);
    std::fflush(stdout);
}

int32_t shim_vkQueueSubmit(void* queue, uint32_t submit_count, const VkSubmitInfo* submits, uint64_t fence) {
    const uint64_t n = g_submit_log_count.fetch_add(1);
    bool suspicious = (!queue) || (submit_count > 0 && !submits);
    if (!suspicious && submits) {
        for (uint32_t i = 0; i < submit_count; ++i) {
            if (submits[i].commandBufferCount > 0 &&
                (!submits[i].pCommandBuffers || !submits[i].pCommandBuffers[0])) {
                suspicious = true;
            }
        }
    }
    if (n < 3 || suspicious) {
        uint32_t cbs = (submit_count > 0 && submits) ? submits[0].commandBufferCount : 0;
        void* cb0 = (cbs > 0 && submits[0].pCommandBuffers) ? submits[0].pCommandBuffers[0] : nullptr;
        uint32_t wsems = (submit_count > 0 && submits) ? submits[0].waitSemaphoreCount : 0;
        uint32_t ssems = (submit_count > 0 && submits) ? submits[0].signalSemaphoreCount : 0;
        std::printf("[PS5Buddy][VkShim] vkQueueSubmit#%llu: queue=%p count=%u cb0=%p(n=%u) wait=%u sig=%u fence=0x%llx\n",
                    static_cast<unsigned long long>(n), queue, submit_count, cb0, cbs, wsems, ssems,
                    static_cast<unsigned long long>(fence));
        std::fflush(stdout);
    }
    if (!g_real_queue_submit) return -1;
    return g_real_queue_submit(queue, submit_count, submits, fence);
}

PFN_vkVoidFunction shim_vkGetDeviceProcAddr(void* device, const char* name) {
    if (!g_real_gdpa || !name) return nullptr;
    PFN_vkVoidFunction fn = g_real_gdpa(device, name);
    if (!fn) return nullptr;
    if (std::strcmp(name, "vkGetDeviceQueue") == 0) {
        g_real_get_queue = reinterpret_cast<PFN_vkGetDeviceQueue>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkGetDeviceQueue);
    }
    if (std::strcmp(name, "vkGetDeviceQueue2") == 0) {
        g_real_get_queue2 = reinterpret_cast<PFN_vkGetDeviceQueue2>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkGetDeviceQueue2);
    }
    if (std::strcmp(name, "vkQueueSubmit") == 0) {
        g_real_queue_submit = reinterpret_cast<PFN_vkQueueSubmit>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkQueueSubmit);
    }
    return fn;
}

PFN_vkVoidFunction shim_vkGetInstanceProcAddr(void* instance, const char* name) {
    if (!g_real_gipa || !name) return nullptr;
    PFN_vkVoidFunction fn = g_real_gipa(instance, name);
    if (!fn) return nullptr;
    if (std::strcmp(name, "vkEnumerateDeviceExtensionProperties") == 0) {
        g_real_enum_dev_exts = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkEnumerateDeviceExtensionProperties);
    }
    if (std::strcmp(name, "vkCreateDevice") == 0) {
        g_real_create_device = reinterpret_cast<PFN_vkCreateDevice>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkCreateDevice);
    }
    if (std::strcmp(name, "vkGetDeviceProcAddr") == 0) {
        g_real_gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkGetDeviceProcAddr);
    }
    if (std::strcmp(name, "vkGetDeviceQueue") == 0) {
        g_real_get_queue = reinterpret_cast<PFN_vkGetDeviceQueue>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkGetDeviceQueue);
    }
    if (std::strcmp(name, "vkGetDeviceQueue2") == 0) {
        g_real_get_queue2 = reinterpret_cast<PFN_vkGetDeviceQueue2>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkGetDeviceQueue2);
    }
    if (std::strcmp(name, "vkQueueSubmit") == 0) {
        g_real_queue_submit = reinterpret_cast<PFN_vkQueueSubmit>(fn);
        return reinterpret_cast<PFN_vkVoidFunction>(&shim_vkQueueSubmit);
    }
    return fn;
}

bool patch_iat_entry(HMODULE mod, const char* target_dll, const char* func_name, void* hook, void** orig_out) {
    if (!mod) return false;
    auto* base = reinterpret_cast<uint8_t*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress || !dir.Size) return false;

    auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; imp->Name; ++imp) {
        const char* dll = reinterpret_cast<const char*>(base + imp->Name);
        if (_stricmp(dll, target_dll) != 0) continue;
        auto* oft = reinterpret_cast<IMAGE_THUNK_DATA*>(
            base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto* ft = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; oft->u1.AddressOfData; ++oft, ++ft) {
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + oft->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), func_name) != 0) continue;
            void* cur = reinterpret_cast<void*>(ft->u1.Function);
            if (cur == hook) return true; // Already patched
            DWORD old_prot = 0;
            if (!VirtualProtect(&ft->u1.Function, sizeof(ft->u1.Function), PAGE_READWRITE, &old_prot)) {
                return false;
            }
            if (orig_out && !*orig_out) {
                *orig_out = cur;
            }
            ft->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
            VirtualProtect(&ft->u1.Function, sizeof(ft->u1.Function), old_prot, &old_prot);
            return true;
        }
    }
    return false;
}

} // namespace

bool install_ps5_vkshim(void* module_handle, const char* module_label) {
    HMODULE mod = static_cast<HMODULE>(module_handle);
    if (!mod) return false;
    void* orig = nullptr;
    if (patch_iat_entry(mod, "vulkan-1.dll", "vkGetInstanceProcAddr",
                        reinterpret_cast<void*>(&shim_vkGetInstanceProcAddr), &orig)) {
        if (!g_real_gipa && orig) {
            g_real_gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(orig);
        }
        std::printf("[PS5Buddy][VkShim] Installed IAT shim on %s (real vkGetInstanceProcAddr=%p)\n",
                    module_label ? module_label : "module",
                    reinterpret_cast<void*>(g_real_gipa));
        std::fflush(stdout);
        return true;
    }
    return false;
}
#else
bool install_ps5_vkshim(void* /*module_handle*/, const char* /*module_label*/) {
    return false;
}
#endif

} // namespace ps5buddy
