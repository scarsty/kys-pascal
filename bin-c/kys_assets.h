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
// 文件读取

enum class MapTiles
{
    World,
    Scene,
    Battle
};





SDL_Surface* loadSurfaceFromFile(const std::string& filename);
SDL_Surface* loadSurfaceFromMem(const char* p, int len);


} // namespace kysppc
