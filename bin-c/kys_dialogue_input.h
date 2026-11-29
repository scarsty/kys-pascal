#pragma once
#include <cstdint>

namespace kysppc
{
// One instance follows consecutive dialogue pages in a GUI session.
class DialogueAdvanceState
{
    static constexpr uint64_t initialDelay = 650;
    static constexpr uint64_t repeatInterval = 350;
    uint64_t nextRepeat_ = 0;
    bool repeated_ = false;
public:
    void reset() { nextRepeat_ = 0; repeated_ = false; }
    // Every release clears the hold; a repeated confirm must not advance again.
    bool release(bool confirm)
    {
        const bool suppress = confirm && repeated_;
        reset();
        return suppress;
    }
    bool held(bool down, uint64_t now)
    {
        if (!down) reset();
        else if (nextRepeat_ == 0) nextRepeat_ = now + initialDelay;
        else if (now >= nextRepeat_)
        {
            repeated_ = true;
            nextRepeat_ = now + repeatInterval;
            return true;
        }
        return false;
    }
};
} // namespace kysppc
