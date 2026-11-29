#pragma once
#include "kys_resource_handle.h"
#include <array>
#include <span>
#include <vector>

namespace kysppc
{
// Coverage is separate from the index: every one of the 256 colors is usable.
struct CachedSprite
{
    ResourceHandle<SDL_Surface, SDL_DestroySurface> surface;
    std::vector<uint8_t> coverage;
    int anchorX = 0, anchorY = 0;
};
using SpriteGroup = std::vector<CachedSprite>;
SpriteGroup decodeSprites(std::span<const int> offsets, std::span<const uint8_t> bytes, SDL_Palette* palette, SDL_Surface* (*loadRaster)(const char*, int) = nullptr);

struct SpriteDraw
{
    const CachedSprite* sprite = nullptr;
    SDL_Rect clip{ };
    int x = 0, y = 0, shadow = 0, alpha = 0, depth = 0, mixAlpha = 0, totalPixels = 0;
    uint32_t mixColor = 0;
    const int16_t* blocks = nullptr;
    int blockX = 0, blockY = 0, blockWidth = 0, blockHeight = 0;
    bool terrain = false;
    std::array<uint8_t, 768> palette{ };
};
void executeSprite(const SpriteDraw& draw, SDL_Surface* target, float scaleX = 1, float scaleY = 1);
}    //namespace kysppc
