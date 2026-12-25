#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace spritz::dsp
{
/** Passes immutable objects, such as samples or wavetables, from the message thread to
    the audio thread. The audio thread never waits, allocates or frees.

    The audio thread holds the newest object and hands out Refs to voices, so a voice can
    finish on the object it started with after a newer one arrives. An object that is no
    longer in use goes onto a list that the message thread empties. */
template <typename Object>
class Handoff
{
    struct Node
    {
        std::shared_ptr<const Object> object;
        Node* nextRetired = nullptr;
        int uses = 0;                                   // audio thread only
    };

public:
    /** Keeps an object alive for the audio thread. Must not outlive the Handoff. */
    class Ref
    {
    public:
        Ref() = default;
        Ref (const Ref& other) : owner (other.owner), node (other.node)     { if (node != nullptr) ++node->uses; }
        Ref (Ref&& other) noexcept : owner (other.owner), node (std::exchange (other.node, nullptr)) {}
        ~Ref()                                                              { reset(); }

        Ref& operator= (Ref other) noexcept
        {
            std::swap (owner, other.owner);
            std::swap (node, other.node);
            return *this;
        }

        void reset()
        {
            if (auto* released = std::exchange (node, nullptr); released != nullptr && --released->uses == 0)
                owner->retire (released);
        }

        const Object* get() const           { return node != nullptr ? node->object.get() : nullptr; }
        const Object* operator->() const    { return get(); }
        const Object& operator*() const     { return *get(); }
        explicit operator bool() const      { return get() != nullptr; }

    private:
        friend class Handoff;
        Ref (Handoff& h, Node* n) : owner (&h), node (n)    { ++node->uses; }

        Handoff* owner = nullptr;
        Node* node = nullptr;
    };

    Handoff() = default;
    Handoff (const Handoff&) = delete;
    Handoff& operator= (const Handoff&) = delete;

    ~Handoff()
    {
        current.reset();
        delete pending.load();
        collect();
    }

    /** Message thread. Replaces anything published earlier; null means nothing to play. */
    void publish (std::shared_ptr<const Object> object)
    {
        collect();
        auto node = std::make_unique<Node>();
        node->object = std::move (object);
        delete pending.exchange (node.release(), std::memory_order_acq_rel);
    }

    /** Message thread. Frees what the audio thread has finished with. publish() does this
        too, so call it only to release memory sooner, for example from a timer. */
    void collect()
    {
        for (auto* node = retired.exchange (nullptr, std::memory_order_acquire); node != nullptr;)
            delete std::exchange (node, node->nextRetired);
    }

    /** Audio thread, at the start of a block. True when a newer object has arrived. */
    bool update()
    {
        if (pending.load (std::memory_order_relaxed) == nullptr)
            return false;

        current = Ref (*this, pending.exchange (nullptr, std::memory_order_acquire));
        return true;
    }

    /** Audio thread. Copy it to keep the object. */
    const Ref& latest() const               { return current; }

private:
    void retire (Node* node)
    {
        node->nextRetired = retired.load (std::memory_order_relaxed);

        // Only the message thread competes, and it takes the whole list, so this repeats at most once.
        while (! retired.compare_exchange_weak (node->nextRetired, node, std::memory_order_release, std::memory_order_relaxed)) {}
    }

    static_assert (std::atomic<Node*>::is_always_lock_free);

    std::atomic<Node*> pending { nullptr }, retired { nullptr };
    Ref current;                                        // audio thread only
};
}
