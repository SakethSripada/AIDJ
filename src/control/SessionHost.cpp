#include "SessionHost.h"
#include <chrono>

namespace spritz::control
{
std::int64_t SessionHost::now() const
{
    if (const auto& clock = session->options().clock) return clock();
    return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count();
}

std::function<void()> SessionHost::listen (std::function<void()> f)
{
    const int number = session->addListener (std::move (f));
    return [s = session, number] { s->removeListener (number); };
}
}
