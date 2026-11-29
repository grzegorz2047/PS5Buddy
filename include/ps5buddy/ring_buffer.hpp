#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ps5buddy {

// Lock-free single-producer, single-consumer (SPSC) fixed-capacity ring buffer.
// Pre-allocated once at startup -> zero heap allocations on real-time audio paths.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4324) // Intentional cache-line alignment padding for lock-free SPSC indices
#endif
template <typename T>
class SpscRingBuffer {
public:
    explicit SpscRingBuffer(size_t min_capacity) {
        size_t cap = 1;
        while (cap < min_capacity + 1) {
            cap <<= 1;
        }
        buffer_.resize(cap);
        mask_ = cap - 1;
    }

    size_t capacity() const noexcept { return mask_; }

    size_t available_read() const noexcept {
        const size_t w = write_idx_.load(std::memory_order_acquire);
        const size_t r = read_idx_.load(std::memory_order_relaxed);
        return (w - r) & mask_;
    }

    size_t available_write() const noexcept {
        return capacity() - available_read();
    }

    // Non-blocking push; drops overflow samples rather than stalling the audio thread.
    size_t push(const T* data, size_t count) noexcept {
        const size_t w = write_idx_.load(std::memory_order_relaxed);
        const size_t r = read_idx_.load(std::memory_order_acquire);
        const size_t free_space = (r - w - 1) & mask_;
        const size_t to_write = (count < free_space) ? count : free_space;

        if (to_write == 0) {
            overflow_count_.fetch_add(count, std::memory_order_relaxed);
            return 0;
        }

        const size_t first_chunk = std::min(to_write, buffer_.size() - w);
        std::memcpy(&buffer_[w], data, first_chunk * sizeof(T));
        const size_t second_chunk = to_write - first_chunk;
        if (second_chunk > 0) {
            std::memcpy(&buffer_[0], data + first_chunk, second_chunk * sizeof(T));
        }

        write_idx_.store((w + to_write) & mask_, std::memory_order_release);
        if (to_write < count) {
            overflow_count_.fetch_add(count - to_write, std::memory_order_relaxed);
        }
        return to_write;
    }

    // Non-blocking pop; returns number of elements actually read.
    size_t pop(T* out, size_t count) noexcept {
        const size_t r = read_idx_.load(std::memory_order_relaxed);
        const size_t w = write_idx_.load(std::memory_order_acquire);
        const size_t avail = (w - r) & mask_;
        const size_t to_read = (count < avail) ? count : avail;

        if (to_read == 0) {
            return 0;
        }

        const size_t first_chunk = std::min(to_read, buffer_.size() - r);
        std::memcpy(out, &buffer_[r], first_chunk * sizeof(T));
        const size_t second_chunk = to_read - first_chunk;
        if (second_chunk > 0) {
            std::memcpy(out + first_chunk, &buffer_[0], second_chunk * sizeof(T));
        }

        read_idx_.store((r + to_read) & mask_, std::memory_order_release);
        return to_read;
    }

    void clear() noexcept {
        read_idx_.store(write_idx_.load(std::memory_order_acquire), std::memory_order_release);
    }

    uint64_t overflow_count() const noexcept {
        return overflow_count_.load(std::memory_order_relaxed);
    }

private:
    std::vector<T> buffer_;
    size_t mask_ = 0;
    alignas(64) std::atomic<size_t> write_idx_{0};
    alignas(64) std::atomic<size_t> read_idx_{0};
    std::atomic<uint64_t> overflow_count_{0};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace ps5buddy
