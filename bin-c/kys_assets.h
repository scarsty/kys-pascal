#pragma once
#include <SDL3/SDL.h>
#include <string>
namespace kysppc
{
enum class MapTiles { World, Scene, Battle };
SDL_Surface* loadSurfaceFromFile(const std::string& filename);
SDL_Surface* loadSurfaceFromMem(const char* bytes, int length);
}
