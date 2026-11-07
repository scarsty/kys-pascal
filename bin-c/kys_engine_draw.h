#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiRenderer;
class GuiResources;
struct TPosition;
struct TBuildInfo;
// 基本绘图
uint32_t getPixel(SDL_Surface* surface, int x, int y);






// RLE8绘图








} // namespace kysppc
