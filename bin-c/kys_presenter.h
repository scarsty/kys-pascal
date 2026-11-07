#pragma once
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <memory>
#include "kys_resource_handle.h"

namespace kysppc
{
class SurfaceHandle;

// Owns this session's web command, glyph and texture caches.
class Presenter
{
public:
#ifdef __EMSCRIPTEN__
    Presenter();
    void bindTarget(const SurfaceHandle& screen, const TextureHandle& texture);
    ~Presenter();
    bool blit(SDL_Surface* source, const SDL_Rect* sourceRect, SDL_Surface* target, SDL_Rect* targetRect);
    bool blitScaled(SDL_Surface* source, const SDL_Rect* sourceRect, SDL_Surface* target, const SDL_Rect* targetRect);
    bool fill(SDL_Surface* target, const SDL_Rect* rect, Uint32 color);
    void pixel(SDL_Surface* target, int x, int y, Uint32 color);
    void glyph(TTF_Font* font, const char* text, int x, int y, SDL_Color color);
    void clear(SDL_Surface* target);
    void shutdown();
    bool present(SDL_Renderer* renderer);
#else
    Presenter() = default;
    void bindTarget(const SurfaceHandle&, const TextureHandle&) {}
    bool blit(SDL_Surface* source, const SDL_Rect* sourceRect, SDL_Surface* target, SDL_Rect* targetRect)
    { return SDL_BlitSurface(source, sourceRect, target, targetRect); }
    bool fill(SDL_Surface* target, const SDL_Rect* rect, Uint32 color)
    { return SDL_FillSurfaceRect(target, rect, color); }
    void pixel(SDL_Surface*, int, int, Uint32) {}
    void glyph(TTF_Font*, const char*, int, int, SDL_Color) {}
    void clear(SDL_Surface*) {}
    void shutdown() {}
    bool present(SDL_Renderer*) { return false; }
#endif
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;
    void destroy(SDL_Surface* surface)
    {
        clear(surface);
        SDL_DestroySurface(surface);
    }
private:
#ifdef __EMSCRIPTEN__
    struct Impl;
    std::unique_ptr<Impl> impl_;
#endif
};

struct SurfaceDeleter
{
    Presenter* presenter;
    void operator()(SDL_Surface* surface) const { presenter->destroy(surface); }
};
using SurfacePtr = std::unique_ptr<SDL_Surface, SurfaceDeleter>;
} // namespace kysppc
