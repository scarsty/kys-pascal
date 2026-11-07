#pragma once
#include <cstdint>
namespace kysppc
{
class GameplayRandom
{
public:
    int next();
    void seed(uint32_t seed) { state_ = seed; }
    const uint32_t& state() const { return state_; }
private:
    uint32_t state_ = 1;
    friend struct GameRuntime;
    friend struct GameFixtureAccess;
};
}
