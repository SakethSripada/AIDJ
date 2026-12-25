#pragma once

namespace spritz::ui
{
/** One press of the mouse that can turn into a drag. After Escape the button is still held, and neither moving it
    nor letting go may do anything until the next press. */
class HeldDrag
{
public:
    enum class End { click, drop, nothing };

    void press()                            { state = State::pressed; }

    /** Whether it is a drag now. */
    bool move (bool isFarEnough)
    {
        if (state == State::pressed && isFarEnough) state = State::dragging;
        return state == State::dragging;
    }

    /** False if there was no drag. */
    bool cancel()
    {
        if (state != State::dragging) return false;
        state = State::canceled;
        return true;
    }

    End release()
    {
        const auto before = std::exchange (state, State::pressed);
        return before == State::dragging ? End::drop : before == State::canceled ? End::nothing : End::click;
    }

private:
    enum class State { pressed, dragging, canceled };
    State state = State::pressed;
};
}
