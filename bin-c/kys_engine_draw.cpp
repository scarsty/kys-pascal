#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_presenter.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <SDL3_image/SDL_image.h>
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

void GuiRenderer::displayImage(const char* fileName, int x, int y)
{

    std::string name(fileName);
    auto [entry, inserted] = gui->surfaces().images.try_emplace(name);
    if (inserted)
    {
        entry->second = loadSurfaceFromFile(checkFileName(view, name));
    }
    SDL_Surface* img = entry->second;
    if (!img)
    {
        return;
    }
    if (x < 0)
    {
        x = preferences.centerX - img->w / 2;
    }
    if (y < 0)
    {
        y = preferences.centerY - img->h / 2;
    }
    SDL_Rect dst = { x, y, img->w, img->h };
    blit(img, nullptr, gui->surfaces().screen, &dst);
}

uint32_t GuiRenderer::colColor(uint8_t num)
{

    if (num * 3 + 2 >= 768)
    {
        return 0;
    }
    return SDL_MapRGB(SDL_GetPixelFormatDetails(gui->surfaces().screen->format),
        SDL_GetSurfacePalette(gui->surfaces().screen),
        gui->aCol[num * 3] * 4, gui->aCol[num * 3 + 1] * 4, gui->aCol[num * 3 + 2] * 4);
}

void GuiRenderer::drawRectangle(SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha)
{

    if (!sur)
    {
        return;
    }
    gui->presenter.rectangle({ x, y, w + 1, h + 1 }, colorin, colorframe, alpha, true);
}

void GuiRenderer::drawRectangleWithoutFrame(SDL_Surface* sur, int x, int y, int w, int h, uint32_t color, int alpha)
{
    if (sur)
    {
        gui->presenter.rectangle({ x, y, w, h }, color, 0, alpha, false);
    }
}

// ---- RLE8绘图 ----

bool GuiRenderer::judgeInScreen(int px, int py, int w, int h, int xs, int ys)
{
    auto& gui = *this->gui;
    return (px + w > 0 && px - xs < screenWidth() && py + h > 0 && py - ys < screenHeight());
}

bool GuiRenderer::judgeInScreen(int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh)
{
    auto& gui = *this->gui;
    return (px + w > xx && px < xx + xw && py + h > yy && py < yy + yh);
}

void GuiRenderer::drawSprite(const char* palette, int num, int px, int py,
    const SpriteGroup& pictures, const char* area, SDL_Surface* target, int shadow)
{
    drawSprite(palette, num, px, py, pictures, area, target, shadow, 0);
}
void GuiRenderer::drawSprite(const char* palette, int num, int px, int py,
    const SpriteGroup& pictures, const char* area, SDL_Surface* target, int shadow, int alpha)
{
    drawSprite(palette, num, px, py, pictures, area, target, shadow, alpha, nullptr, nullptr, 0, 0, 0, 0, 0);
}
void GuiRenderer::drawSprite(const char* palette, int num, int px, int py,
    const SpriteGroup& pictures, const char* area, SDL_Surface* target, int shadow, int alpha,
    char* blocks, const char* position, int widthW, int heightW,
    int depth, uint32_t mixColor, int mixAlpha, int totalPixels)
{
    if (num < 0 || num >= int(pictures.size()))
    {
        return;
    }
    if (!target)
    {
        target = gui->surfaces().screen;
    }
    if (!target)
    {
        return;
    }
    SpriteDraw draw;
    draw.sprite = &pictures[num];
    draw.x = px;
    draw.y = py;
    draw.clip = area ? *reinterpret_cast<const SDL_Rect*>(area) : SDL_Rect{ 0, 0, target->w, target->h };
    draw.shadow = shadow;
    draw.alpha = alpha;
    draw.depth = depth;
    draw.mixColor = mixColor;
    draw.mixAlpha = mixAlpha;
    draw.totalPixels = totalPixels;
    draw.blocks = reinterpret_cast<const int16_t*>(blocks);
    if (position)
    {
        const auto& p = *reinterpret_cast<const TPosition*>(position);
        draw.blockX = p.x;
        draw.blockY = p.y;
    }
    draw.terrain = target != gui->surfaces().screen;
    draw.blockWidth = draw.terrain ? target->w : widthW;
    draw.blockHeight = draw.terrain ? target->h : heightW;
    std::memcpy(draw.palette.data(), palette, draw.palette.size());
    gui->presenter.sprite(std::move(draw), target);
}

TPosition GuiRenderer::getPositionOnScreen(int x, int y, int centerX, int centerY)
{
    auto& gui = *this->gui;
    TPosition p;
    p.x = -(x - centerX) * 18 + (y - centerY) * 18 + preferences.centerX;
    p.y = (x - centerX) * 9 + (y - centerY) * 9 + preferences.centerY;
    return p;
}

} // namespace kysppc
