#pragma once

#include <cstdint>

namespace ps5buddy {

struct MemorySnapshot {
    uint64_t process_rss_bytes = 0;
    uint64_t system_total_bytes = 0;
    uint64_t system_available_bytes = 0;

    double process_rss_mb() const noexcept {
        return static_cast<double>(process_rss_bytes) / (1024.0 * 1024.0);
    }

    double system_available_mb() const noexcept {
        return static_cast<double>(system_available_bytes) / (1024.0 * 1024.0);
    }
};

struct MemoryBudgetVerdict {
    MemorySnapshot snapshot;
    bool rss_exceeded = false;
    bool system_memory_low = false;
};

// Samples live process RSS and OS available RAM (Windows, Linux, FreeBSD).
MemorySnapshot sample_memory_usage();

// Evaluates sampled memory against daemon budget limits.
MemoryBudgetVerdict evaluate_memory_budget(const MemorySnapshot& snap,
                                           uint64_t max_daemon_rss_mb,
                                           uint64_t min_system_free_mb);

} // namespace ps5buddy
