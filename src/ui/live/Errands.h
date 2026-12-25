#pragma once

#include "session/work/Workers.h"
#include <juce_events/juce_events.h>
#include <memory>

namespace spritz::ui
{
/** Does things for the window that could take a while, one after the other on a thread of their own, and brings what
    comes of them back to the message thread. After it is gone nothing comes back any more. */
class Errands
{
public:
    Errands() : workers (1, session::Workers::Urgency::normal) {}
    ~Errands()                                  { alive.reset(); workers.stop(); }

    void run (std::function<void()> work)       { workers.post (std::move (work)); }

    /** `work` returns something, and `done` gets it on the message thread. */
    template <class Work, class Done>
    void run (Work work, Done done)
    {
        workers.post ([work = std::move (work), done = std::move (done), token = std::weak_ptr<int> (alive)]
        {
            auto result = std::make_shared<decltype (work())> (work());
            juce::MessageManager::callAsync ([done, token, result] { if (! token.expired()) done (std::move (*result)); });
        });
    }

    /** Runs `done` on the message thread, from any thread, unless this is gone by then. */
    void later (std::function<void()> done) const
    {
        juce::MessageManager::callAsync ([done = std::move (done), token = std::weak_ptr<int> (alive)] { if (! token.expired()) done(); });
    }

private:
    std::shared_ptr<int> alive = std::make_shared<int>();
    session::Workers workers;
};
}
