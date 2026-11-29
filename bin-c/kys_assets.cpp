#include "kys_assets.h"

#include <SDL3_image/SDL_image.h>

namespace kysppc
{

SDL_Surface* loadSurfaceFromFile(const std::string& filename)
{
    return IMG_Load(filename.c_str());
}

SDL_Surface* loadSurfaceFromMem(const char* p, int len)
{
    SDL_IOStream* io = SDL_IOFromMem((void*)p, len);
    if (!io)
    {
        return nullptr;
    }
    return IMG_Load_IO(io, true);
}

} // namespace kysppc
