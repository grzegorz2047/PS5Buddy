#include "ps5buddy/memory_watchdog.hpp"

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <fstream>
#include <sstream>
#include <string>
#elif defined(__FreeBSD__)
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

namespace ps5buddy {

MemorySnapshot sample_memory_usage() {
    MemorySnapshot snap{};

#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
        snap.process_rss_bytes = static_cast<uint64_t>(pmc.WorkingSetSize);
    }
    MEMORYSTATUSEX mst{};
    mst.dwLength = sizeof(mst);
    if (GlobalMemoryStatusEx(&mst)) {
        snap.system_total_bytes = static_cast<uint64_t>(mst.ullTotalPhys);
        snap.system_available_bytes = static_cast<uint64_t>(mst.ullAvailPhys);
    }

#elif defined(__linux__)
    {
        std::ifstream f("/proc/self/status");
        std::string line;
        while (std::getline(f, line)) {
            if (line.rfind("VmRSS:", 0) == 0) {
                std::istringstream iss(line.substr(6));
                uint64_t kb = 0;
                if (iss >> kb) {
                    snap.process_rss_bytes = kb * 1024ULL;
                }
                break;
            }
        }
    }
    {
        std::ifstream f("/proc/meminfo");
        std::string line;
        while (std::getline(f, line)) {
            if (line.rfind("MemTotal:", 0) == 0) {
                std::istringstream iss(line.substr(9));
                uint64_t kb = 0;
                if (iss >> kb) {
                    snap.system_total_bytes = kb * 1024ULL;
                }
            } else if (line.rfind("MemAvailable:", 0) == 0) {
                std::istringstream iss(line.substr(13));
                uint64_t kb = 0;
                if (iss >> kb) {
                    snap.system_available_bytes = kb * 1024ULL;
                }
            }
        }
    }

#elif defined(__FreeBSD__)
    {
        struct rusage ru{};
        if (getrusage(RUSAGE_SELF, &ru) == 0) {
            snap.process_rss_bytes = static_cast<uint64_t>(ru.ru_maxrss) * 1024ULL;
        }
        uint64_t physmem = 0;
        size_t len = sizeof(physmem);
        if (sysctlbyname("hw.physmem", &physmem, &len, nullptr, 0) == 0) {
            snap.system_total_bytes = physmem;
        }
        uint32_t free_pages = 0;
        uint32_t inactive_pages = 0;
        int page_size = 4096;
        size_t u32_len = sizeof(uint32_t);
        size_t int_len = sizeof(int);
        (void)sysctlbyname("hw.pagesize", &page_size, &int_len, nullptr, 0);
        (void)sysctlbyname("vm.stats.vm.v_free_count", &free_pages, &u32_len, nullptr, 0);
        u32_len = sizeof(uint32_t);
        (void)sysctlbyname("vm.stats.vm.v_inactive_count", &inactive_pages, &u32_len, nullptr, 0);
        snap.system_available_bytes =
            (static_cast<uint64_t>(free_pages) + static_cast<uint64_t>(inactive_pages)) *
            static_cast<uint64_t>(page_size);
    }
#endif

    return snap;
}

MemoryBudgetVerdict evaluate_memory_budget(const MemorySnapshot& snap,
                                           uint64_t max_daemon_rss_mb,
                                           uint64_t min_system_free_mb) {
    MemoryBudgetVerdict v{};
    v.snapshot = snap;
    if (max_daemon_rss_mb > 0 && snap.process_rss_bytes > max_daemon_rss_mb * 1024ULL * 1024ULL) {
        v.rss_exceeded = true;
    }
    if (min_system_free_mb > 0 &&
        snap.system_available_bytes > 0 &&
        snap.system_available_bytes < min_system_free_mb * 1024ULL * 1024ULL) {
        v.system_memory_low = true;
    }
    return v;
}

} // namespace ps5buddy
