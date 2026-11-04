#include "kys_frontend.h"
#include "kys_type.h"
#include <cstdlib>

int GameRandom()
{
    GameRandomState = GameRandomState * 1664525u + 1013904223u;
    return static_cast<int>(GameRandomState >> 1);
}

void SeedGameRandom(uint32_t seed) { GameRandomState = seed; }

int VisualRandom() { return std::rand(); }

int ScreenWidth() { return screen ? screen->w : CENTER_X * 2; }

int ScreenHeight() { return screen ? screen->h : CENTER_Y * 2; }
