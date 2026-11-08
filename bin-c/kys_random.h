#pragma once
#include <cstdint>
namespace kysppc
{
uint32_t systemRandomSeed();
class GameplayRandom
{
public:
    GameplayRandom() : state_(systemRandomSeed()) {}
    int next();
    void seed(uint32_t seed) { state_ = seed; }
    const uint32_t& state() const { return state_; }
private:
    uint32_t state_;
    friend class Game;
    friend struct GameFixtureAccess;
};
}
