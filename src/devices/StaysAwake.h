#pragma once

#include <memory>

namespace spritz::devices
{
/** Keeps the computer and its screen from going to sleep while music plays or is recorded, also when another
    program is in front. */
class StaysAwake
{
public:
    StaysAwake();
    ~StaysAwake();

    /** Call it now and then. It lets go a minute after the last sound, so that a pause doesn't darken the screen. */
    void update (bool isNeeded, double seconds);
    bool isOn() const                           { return hold != nullptr; }

    static constexpr double patience = 60;

private:
    struct Hold;
    std::unique_ptr<Hold> hold;
    double neededAt = -1.0e9;
};
}
