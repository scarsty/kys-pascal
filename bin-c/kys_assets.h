#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TPosition;
struct TBuildInfo;
// 文件读取
void readTiles(GuiContext& game);
enum class MapTiles
{
    World,
    Scene,
    Battle
};
void ensureMapTiles(GuiContext& game, MapTiles tiles);
void ensurePortraits(GuiContext& game);
void ensureEffects(GuiContext& game);
void initialFonts(GuiContext& game);
void freeFileBuffer(char*& p);

SDL_Surface* loadSurfaceFromFile(const std::string& filename);
SDL_Surface* loadSurfaceFromMem(const char* p, int len);


} // namespace kysppc
