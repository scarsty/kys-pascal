#include "kys_presenter.h"
#include "kys_gui_resources.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <variant>

namespace kysppc
{
struct Presenter::Impl
{
    const SurfaceHandle* screen = nullptr;
    SDL_ScaleMode scaleMode = SDL_SCALEMODE_NEAREST;
    struct Blit
    {
        SDL_Surface* image;
        SDL_Rect source;
        SDL_BlendMode blend;
        SDL_Color modulation;
    };
    struct Glyph
    {
        TTF_Font* font;
        std::string text;
        SDL_Color color;
    };
    struct Rectangle
    {
        Uint32 inside, frame;
        int alpha;
        bool framed;
    };
    struct Command
    {
        SDL_Rect destination, clip;
        std::variant<Blit, Glyph, Rectangle, Uint32, SpriteDraw> operation;
    };
    std::vector<Command> commands;
    std::map<std::pair<TTF_Font*, int>, FontHandle> fonts;
    std::map<std::tuple<TTF_Font*, int, std::string>, ResourceHandle<SDL_Surface, SDL_DestroySurface>> glyphs;
    ResourceHandle<SDL_Surface, SDL_DestroySurface> output;
    TextureHandle texture;
    SDL_Rect bounds() const
    {
        SDL_Rect r;
        SDL_GetSurfaceClipRect(screen->get(), &r);
        return r;
    }
    static SDL_Rect scaled(SDL_Rect r, float sx, float sy)
    {
        int x = std::lround(r.x * sx), y = std::lround(r.y * sy);
        return { x, y, int(std::lround((r.x + r.w) * sx)) - x, int(std::lround((r.y + r.h) * sy)) - y };
    }
    void execute(SDL_Surface* target)
    {
        const float sx = float(target->w) / screen->get()->w, sy = float(target->h) / screen->get()->h;
        for (const auto& command : commands)
        {
            SDL_Rect clip = scaled(command.clip, sx, sy), dst = scaled(command.destination, sx, sy);
            SDL_SetSurfaceClipRect(target, &clip);
            if (const auto* draw = std::get_if<Blit>(&command.operation))
            {
                SDL_BlendMode blend;
                SDL_Color modulation;
                SDL_GetSurfaceBlendMode(draw->image, &blend);
                SDL_GetSurfaceColorMod(draw->image, &modulation.r, &modulation.g, &modulation.b);
                SDL_GetSurfaceAlphaMod(draw->image, &modulation.a);
                SDL_SetSurfaceBlendMode(draw->image, draw->blend);
                SDL_SetSurfaceColorMod(draw->image, draw->modulation.r, draw->modulation.g, draw->modulation.b);
                SDL_SetSurfaceAlphaMod(draw->image, draw->modulation.a);
                SDL_BlitSurfaceScaled(draw->image, &draw->source, target, &dst, scaleMode);
                SDL_SetSurfaceBlendMode(draw->image, blend);
                SDL_SetSurfaceColorMod(draw->image, modulation.r, modulation.g, modulation.b);
                SDL_SetSurfaceAlphaMod(draw->image, modulation.a);
            }
            else if (const auto* draw = std::get_if<Glyph>(&command.operation))
            {
                const int size = std::max(1, int(std::lround(TTF_GetFontSize(draw->font) * sy)));
                auto& image = glyphs[{ draw->font, size, draw->text }];
                if (!image)
                {
                    auto& font = fonts[{ draw->font, size }];
                    if (!font)
                    {
                        font = TTF_CopyFont(draw->font);
                        if (!font || !TTF_SetFontSize(font, float(size)))
                        {
                            continue;
                        }
                    }
                    image = TTF_RenderText_Blended(font, draw->text.c_str(), draw->text.size(), { 255, 255, 255, 255 });
                }
                if (image)
                {
                    SDL_SetSurfaceColorMod(image, draw->color.r, draw->color.g, draw->color.b);
                    SDL_SetSurfaceAlphaMod(image, draw->color.a);
                    SDL_BlitSurface(image, nullptr, target, &dst);
                }
            }
            else if (const auto* draw = std::get_if<SpriteDraw>(&command.operation))
            {
                executeSprite(*draw, target, sx, sy);
            }
            else if (const auto* color = std::get_if<Uint32>(&command.operation))
            {
                SDL_FillSurfaceRect(target, &dst, *color);
            }
            else if (const auto* draw = std::get_if<Rectangle>(&command.operation))
            {
                SDL_Rect region, targetBounds{ 0, 0, target->w, target->h };
                if (!SDL_GetRectIntersection(&dst, &clip, &region) || !SDL_GetRectIntersection(&region, &targetBounds, &region))
                {
                    continue;
                }
                for (int y = region.y; y < region.y + region.h; ++y)
                {
                    auto* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(target->pixels) + y * target->pitch);
                    for (int x = region.x; x < region.x + region.w; ++x)
                    {
                        int ix = int((x - dst.x) / sx), iy = int((y - dst.y) / sy);
                        int w = command.destination.w - 1, h = command.destination.h - 1;
                        int l1 = ix + iy, l2 = w - ix + iy, l3 = ix + h - iy, l4 = w - ix + h - iy;
                        if (draw->framed && std::min({ l1, l2, l3, l4 }) < 4)
                        {
                            continue;
                        }
                        Uint32 color = draw->inside;
                        int alpha = draw->alpha * 255 / 100;
                        if (draw->framed && (ix == 0 || iy == 0 || ix == w || iy == h || std::min({ l1, l2, l3, l4 }) == 4))
                        {
                            color = draw->frame;
                            alpha = int(250 - std::abs(double(ix) / std::max(1, w) + double(iy) / std::max(1, h) - 1) * 150);
                        }
                        Uint32 old = row[x], mixed = 0xff000000u;
                        for (int shift : { 0, 8, 16 })
                        {
                            mixed |= (((color >> shift & 255) * alpha + (old >> shift & 255) * (255 - alpha)) / 255) << shift;
                        }
                        row[x] = mixed;
                    }
                }
            }
        }
        SDL_SetSurfaceClipRect(target, nullptr);
        commands.clear();
    }
};
Presenter::Presenter() : impl_(std::make_unique<Impl>()) { }
Presenter::~Presenter() = default;
void Presenter::setScaleMode(SDL_ScaleMode mode) { impl_->scaleMode = mode; }
void Presenter::bindTarget(const SurfaceHandle& screen) { impl_->screen = &screen; }
bool Presenter::blitScaled(SDL_Surface* source, const SDL_Rect* sourceRect, SDL_Surface* target, const SDL_Rect* targetRect)
{
    if (!source || !target)
    {
        return false;
    }
    if (!impl_->screen || target != impl_->screen->get())
    {
        return SDL_BlitSurfaceScaled(source, sourceRect, target, targetRect, SDL_SCALEMODE_NEAREST);
    }
    SDL_Rect src = sourceRect ? *sourceRect : SDL_Rect{ 0, 0, source->w, source->h };
    SDL_Rect dst = targetRect ? *targetRect : SDL_Rect{ 0, 0, src.w, src.h };
    SDL_BlendMode blend;
    SDL_Color mod;
    SDL_GetSurfaceBlendMode(source, &blend);
    SDL_GetSurfaceColorMod(source, &mod.r, &mod.g, &mod.b);
    SDL_GetSurfaceAlphaMod(source, &mod.a);
    impl_->commands.push_back({ dst, impl_->bounds(), Impl::Blit{ source, src, blend, mod } });
    return true;
}
bool Presenter::blit(SDL_Surface* source, const SDL_Rect* sourceRect, SDL_Surface* target, SDL_Rect* targetRect)
{
    if (!source)
    {
        return false;
    }
    SDL_Rect dst{ targetRect ? targetRect->x : 0, targetRect ? targetRect->y : 0, sourceRect ? sourceRect->w : source->w, sourceRect ? sourceRect->h : source->h };
    return blitScaled(source, sourceRect, target, &dst);
}
bool Presenter::fill(SDL_Surface* target, const SDL_Rect* rect, Uint32 color)
{
    if (!impl_->screen || target != impl_->screen->get())
    {
        return SDL_FillSurfaceRect(target, rect, color);
    }
    SDL_Rect dst = rect ? *rect : SDL_Rect{ 0, 0, target->w, target->h };
    impl_->commands.push_back({ dst, impl_->bounds(), color });
    return true;
}
void Presenter::rectangle(SDL_Rect rect, Uint32 inside, Uint32 frame, int alpha, bool framed)
{ impl_->commands.push_back({ rect, impl_->bounds(), Impl::Rectangle{ inside, frame, alpha, framed } }); }
void Presenter::sprite(SpriteDraw draw, SDL_Surface* target)
{
    if (!impl_->screen || target != impl_->screen->get())
    {
        executeSprite(draw, target);
        return;
    }
    impl_->commands.push_back({ { }, impl_->bounds(), std::move(draw) });
}
void Presenter::glyph(TTF_Font* font, const char* text, int x, int y, SDL_Color color)
{ impl_->commands.push_back({ { x, y, 0, 0 }, impl_->bounds(), Impl::Glyph{ font, text, color } }); }
void Presenter::clear(SDL_Surface* target)
{
    if (impl_->screen && target == impl_->screen->get())
    {
        impl_->commands.clear();
    }
}
void Presenter::shutdown()
{
    impl_->commands.clear();
    impl_->glyphs.clear();
    impl_->fonts.clear();
    impl_->texture.reset();
    impl_->output.reset();
}
void Presenter::execute(SDL_Surface* target) { impl_->execute(target); }
size_t Presenter::commandCount() const { return impl_->commands.size(); }
bool Presenter::present(SDL_Renderer* renderer)
{
    if (impl_->commands.empty())
    {
        return false;
    }
    int w, h;
    if (!SDL_GetRenderOutputSize(renderer, &w, &h) || w <= 0 || h <= 0)
    {
        return false;
    }
    if (!impl_->output || !impl_->texture || impl_->output->w != w || impl_->output->h != h)
    {
        impl_->output = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
        impl_->texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!impl_->output || !impl_->texture)
        {
            return false;
        }
        impl_->glyphs.clear();
        impl_->fonts.clear();
    }
    impl_->execute(impl_->output);
    return SDL_UpdateTexture(impl_->texture, nullptr, impl_->output->pixels, impl_->output->pitch)
        && SDL_RenderTexture(renderer, impl_->texture, nullptr, nullptr);
}
}    //namespace kysppc
