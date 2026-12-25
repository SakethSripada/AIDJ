#pragma once

#include "engine/Engine.h"
#include <atomic>
#include <memory>
#include <utility>

namespace spritz::engine
{
/** Whatever owns memory and is handed to the audio thread: a plan, a track for a deck, or the sound
    of a track. Only one of them is filled in. */
struct Parcel
{
    std::shared_ptr<const CompiledPlan> plan;
    Frame validFrom = 0;                                // of the plan, or of one that it replaced before the audio thread saw it

    DeckMedia media;                                    // for load(); `asset` and `track` also for the others
    double beats = 0;                                   // of a sample

    int uses = 0;                                       // audio thread only
    Parcel* next = nullptr;
};

/** Where the audio thread leaves what it has finished with. Another thread empties it. */
class ParcelBin
{
public:
    ParcelBin() = default;
    ParcelBin (const ParcelBin&) = delete;
    ParcelBin& operator= (const ParcelBin&) = delete;
    ~ParcelBin()                                        { empty(); }

    /** Audio thread. */
    void put (Parcel* parcel) noexcept
    {
        parcel->next = first.load (std::memory_order_relaxed);

        // Only empty() competes, and it takes the whole list, so this repeats at most once.
        while (! first.compare_exchange_weak (parcel->next, parcel, std::memory_order_release, std::memory_order_relaxed)) {}
    }

    void empty()
    {
        for (auto* parcel = first.exchange (nullptr, std::memory_order_acquire); parcel != nullptr;)
            delete std::exchange (parcel, parcel->next);
    }

private:
    std::atomic<Parcel*> first { nullptr };
};

/** Keeps a parcel for as long as the audio thread needs it. For the audio thread only, so counting is
    plain arithmetic. Must not outlive the bin. */
class ParcelRef
{
public:
    ParcelRef() = default;
    ParcelRef (ParcelBin& b, Parcel* p) : bin (&b), parcel (p)              { if (parcel != nullptr) ++parcel->uses; }
    ParcelRef (const ParcelRef& other) : bin (other.bin), parcel (other.parcel) { if (parcel != nullptr) ++parcel->uses; }
    ParcelRef (ParcelRef&& other) noexcept : bin (other.bin), parcel (std::exchange (other.parcel, nullptr)) {}
    ~ParcelRef()                                        { reset(); }

    ParcelRef& operator= (ParcelRef other) noexcept
    {
        std::swap (bin, other.bin);
        std::swap (parcel, other.parcel);
        return *this;
    }

    void reset() noexcept
    {
        if (auto* released = std::exchange (parcel, nullptr); released != nullptr && --released->uses == 0)
            bin->put (released);
    }

    const Parcel* operator->() const                    { return parcel; }
    const Parcel* get() const                           { return parcel; }
    const CompiledPlan* plan() const                    { return parcel != nullptr ? parcel->plan.get() : nullptr; }
    explicit operator bool() const                      { return parcel != nullptr; }
    bool operator== (const ParcelRef& other) const      { return parcel == other.parcel; }

private:
    ParcelBin* bin = nullptr;
    Parcel* parcel = nullptr;
};
}
