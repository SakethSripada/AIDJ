#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace spritz::engine
{
/** A queue from one thread to one other thread. Neither ever waits. */
template <typename Item, std::size_t capacity>
class SpscQueue
{
    static_assert ((capacity & (capacity - 1)) == 0, "a power of two");

public:
    /** False if it is full. */
    bool push (const Item& item) noexcept
    {
        const auto end = written.load (std::memory_order_relaxed);
        if (end - taken.load (std::memory_order_acquire) == capacity) return false;

        items[end & (capacity - 1)] = item;
        written.store (end + 1, std::memory_order_release);
        return true;
    }

    /** False if it is empty. */
    bool pop (Item& item) noexcept
    {
        const auto start = taken.load (std::memory_order_relaxed);
        if (start == written.load (std::memory_order_acquire)) return false;

        item = items[start & (capacity - 1)];
        taken.store (start + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<Item, capacity> items {};
    alignas (64) std::atomic<std::size_t> written { 0 };
    alignas (64) std::atomic<std::size_t> taken { 0 };
};
}
