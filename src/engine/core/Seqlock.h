#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <type_traits>

namespace spritz::engine
{
/** One value that a single thread writes without ever waiting and any thread may read. A reader that
    meets a write starts over, so what it gets is always one consistent state. */
template <typename Value>
class Seqlock
{
    static_assert (std::is_trivially_copyable_v<Value>);
    static constexpr std::size_t numWords = (sizeof (Value) + 7) / 8;

public:
    void write (const Value& value) noexcept
    {
        std::array<std::uint64_t, numWords> plain {};
        std::memcpy (plain.data(), &value, sizeof (Value));

        const auto version = versions.load (std::memory_order_relaxed);
        versions.store (version + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        for (std::size_t i = 0; i < numWords; ++i)
            words[i].store (plain[i], std::memory_order_relaxed);

        versions.store (version + 2, std::memory_order_release);
    }

    Value read() const noexcept
    {
        std::array<std::uint64_t, numWords> plain;

        for (;;)
        {
            const auto before = versions.load (std::memory_order_acquire);

            if ((before & 1u) == 0)
            {
                for (std::size_t i = 0; i < numWords; ++i)
                    plain[i] = words[i].load (std::memory_order_relaxed);

                std::atomic_thread_fence (std::memory_order_acquire);
                if (versions.load (std::memory_order_relaxed) == before)
                    break;
            }

            std::this_thread::yield();
        }

        Value value;
        std::memcpy (static_cast<void*> (&value), plain.data(), sizeof (Value));
        return value;
    }

private:
    std::atomic<std::uint64_t> versions { 0 };
    std::array<std::atomic<std::uint64_t>, numWords> words {};
};
}
