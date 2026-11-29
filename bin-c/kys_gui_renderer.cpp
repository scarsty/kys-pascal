#include "kys_gui_renderer.h"
#include "kys_gui_resources.h"
#include "kys_content.h"
#include "kys_content_io.h"
#include "kys_draw.h"
#include "kys_frontend.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_presentation.h"
#include "mods/mod.h"
#include "filefunc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <format>
#include <numbers>
#include <stdexcept>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace kysppc
{

GuiRenderer::GuiRenderer(GameView source, GuiDisplayState& display, GuiAnimationState& clock, GuiPreferences& settings, AudioPlayer& player) : display(display), preferences(settings), audio(player), view(source), animation(clock), gui(std::make_unique<Data>()) { }
GuiRenderer::~GuiRenderer() = default;

SceneImage GuiRenderer::sceneImage() const
{
    auto image = captureSceneImage(view.state);
    if (animation.sceneIdle) image.step = 0;
    // Ambient animation is a display clock. The script-defined current/start/end
    // pictures stay authoritative; rendering never advances those record words.
    for (auto& object : image.objects)
    {
        const int first = object[7], last = object[6];
        if (first < last)
        {
            const unsigned frames = (last - first) / 2 + 1;
            const unsigned initial = object[5] >= first && object[5] <= last ? (object[5] - first) / 2 : 0;
            object[5] = first + 2 * ((initial + animation.ambientFrame) % frames);
        }
    }
    return image;
}

void GuiRenderer::clearBattlePortraits()
{
    gui->presenter.clear(gui->surfaces().screen);
    gui->bHead.clear();
    for (auto& group : gui->fSprites)
    {
        group.clear();
    }
    gui->mapDirty = true;
}
const SurfaceResources& GuiRenderer::surfaces() const { return gui->surfaces(); }
bool GuiRenderer::blit(SDL_Surface* from, const SDL_Rect* source, SDL_Surface* to, SDL_Rect* destination)
{ return gui->presenter.blit(from, source, to, destination); }
void GuiRenderer::startTextInput(const SDL_Rect& area) { SDL_StartTextInput(gui->window); SDL_SetTextInputArea(gui->window, &area, 0); }
void GuiRenderer::stopTextInput() { SDL_StopTextInput(gui->window); }

int GuiRenderer::screenWidth()
{
    return gui->surfaces().screen ? gui->surfaces().screen->w : preferences.centerX * 2;
}

int GuiRenderer::screenHeight()
{
    return gui->surfaces().screen ? gui->surfaces().screen->h : preferences.centerY * 2;
}

void GuiRenderer::applyRenderScale()
{
    gui->presenter.setScaleMode(preferences.smooth == 0 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
}

void GuiRenderer::presentFrame()
{
    if (display.painting || !gui->renderer || !gui->surfaces().screen)
    {
        return;
    }
    audio.poll();
    if (!display.frameRequested) return;
    display.frameRequested = false;
    repaint();
    if (!gui->presenter.present(gui->renderer))
    {
        return;
    }
    SDL_RenderPresent(gui->renderer);
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gamePresented(); });
#endif
}

void GuiRenderer::transBlackScreen()
{

    drawRectangleWithoutFrame(gui->surfaces().screen, 0, 0, preferences.centerX * 2, preferences.centerY * 2, 0, 50);
}

void GuiRenderer::resizeWindow(int w, int h)
{
    auto& gui = *this->gui;
    preferences.resolutionX = w;
    preferences.resolutionY = h;
}

void GuiRenderer::switchFullscreen()
{
    if (!gui->window)
    {
        return;
    }
    bool targetFullscreen = (preferences.fullscreen == 0);
    SDL_SetWindowFullscreen(gui->window, targetFullscreen);

    uint64_t flags = SDL_GetWindowFlags(gui->window);
    preferences.fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
    SDL_GetWindowSize(gui->window, &preferences.resolutionX, &preferences.resolutionY);
    requestFrame();
}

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

// ---- 文字绘制 ----

TTF_Font* GuiRenderer::chineseGlyphFont(uint32_t codepoint)
{
    // A BOM in the opening text has no visible glyph in either font.
    if (codepoint != 0xFEFF && !TTF_FontHasGlyph(gui->chineseFont, codepoint))
    {
        if (!gui->fullChineseFontAttempted)
        {
            gui->fullChineseFontAttempted = true;
            gui->fullChineseFont = TTF_OpenFont(checkFileName(view, "resource/chinese-full.ttf").c_str(), preferences.chineseFontSize);
        }
        if (gui->fullChineseFont) return gui->fullChineseFont;
    }
    return gui->chineseFont;
}

void GuiRenderer::drawText(const std::string& word, int xPos, int yPos, uint32_t color)
{

    SDL_Surface* sur = gui->surfaces().screen;
    if (!sur || word.empty())
    {
        return;
    }
    initialFonts();
    if (!gui->chineseFont)
    {
        return;
    }
    std::string text = word;
    if (preferences.simple == 1)
    {
        text = conversion.toSimplified(view, text);
    }

    uint8_t r, g, b;
    SDL_GetRGB(color, SDL_GetPixelFormatDetails(sur->format), SDL_GetSurfacePalette(sur), &r, &g, &b);

    for (size_t i = 0; i < text.size();)
    {
        const uint8_t c = text[i];
        const size_t count = c < 128 ? 1 : c < 0xe0 ? 2 :
            c < 0xf0                                ? 3 :
                                                      4;
        if (i + count > text.size())
        {
            break;
        }
        if (c > 32)
        {
            uint32_t codepoint = c & (count == 1 ? 127 : count == 2 ? 31 :
                                         count == 3                 ? 15 :
                                                                      7);
            for (size_t j = 1; j < count; ++j)
            {
                codepoint = (codepoint << 6) | (text[i + j] & 63);
            }
            const auto glyph = text.substr(i, count);
            gui->presenter.glyph(c < 128 ? gui->englishFont.get() : chineseGlyphFont(codepoint), glyph.c_str(), xPos, yPos + (c < 128 ? 2 : 0), { r, g, b, 255 });
        }
        xPos += count >= 3 ? 20 : 10;
        i += count;
    }
}

void GuiRenderer::drawEngText(const std::string& word, int xPos, int yPos, uint32_t color)
{

    drawText(word, xPos, yPos + 2, color);
}

void GuiRenderer::drawShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawText(word, xPos + 1, yPos, color2);
    drawText(word, xPos, yPos, color1);
}

void GuiRenderer::drawEngShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawShadowText(word, xPos, yPos, color1, color2);
}

void GuiRenderer::drawBig5Text(const char* str, int xPos, int yPos, uint32_t color)
{

    std::string utf8 = cp950toutf8(str);
    drawText(utf8, xPos, yPos, color);
}

void GuiRenderer::drawBig5ShadowText(const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    std::string utf8 = cp950toutf8(word);
    drawText(utf8, xPos + 1, yPos, color2);
    drawText(utf8, xPos, yPos, color1);
}

void GuiRenderer::drawTextWithRectNoUpdate(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(gui->surfaces().screen, x, y, w, 28, 0, colColor(0xFF), 50);
    drawShadowText(word, x + 3, y + 3, color1, color2);
}

static SpriteGroup loadSprites(const std::string& index, const std::string& group, SDL_Palette* palette)
{
    std::vector<int> offsets;
    std::vector<uint8_t> bytes;
    loadIdxGrp(index, group, offsets, bytes);
    return decodeSprites(offsets, bytes, palette, loadSurfaceFromMem);
}

void GuiRenderer::readTiles()
{
    gui->palette = SDL_CreatePalette(256);
    SDL_Color colors[256];
    for (int i = 0; i < 256; ++i)
    {
        colors[i] = { uint8_t(gui->aCol[i * 3] * 4), uint8_t(gui->aCol[i * 3 + 1] * 4), uint8_t(gui->aCol[i * 3 + 2] * 4), 255 };
    }
    SDL_SetPaletteColors(gui->palette, colors, 0, 256);
    const auto path = view.content.appPath;
    gui->titleSprites = loadSprites(path + "resource/title.idx", path + "resource/title.grp", gui->palette);
    // Cloud creation needs the count before world sprites are first drawn.
    gui->cPicAmount = int(readBinaryVector<int>(path + "resource/cloud.idx").size());
}

void GuiRenderer::ensureMapTiles(MapTiles tiles)
{
    const auto path = view.content.appPath;
    switch (tiles)
    {
    case MapTiles::World:
        if (gui->mSprites.empty())
        {
            gui->mSprites = loadSprites(path + "resource/mmap.idx", path + "resource/mmap.grp", gui->palette);
        }
        if (gui->cSprites.empty())
        {
            gui->cSprites = loadSprites(path + "resource/cloud.idx", path + "resource/cloud.grp", gui->palette);
        }
        gui->mPicAmount = int(gui->mSprites.size());
        gui->cPicAmount = int(gui->cSprites.size());
        break;
    case MapTiles::Scene:
        if (gui->sSprites.empty())
        {
            gui->sSprites = loadSprites(path + "resource/sdx", path + "resource/smp", gui->palette);
        }
        gui->sPicAmount = int(gui->sSprites.size());
        break;
    case MapTiles::Battle:
        if (gui->wSprites.empty())
        {
            gui->wSprites = loadSprites(path + "resource/wdx", path + "resource/wmp", gui->palette);
        }
        gui->bPicAmount = int(gui->wSprites.size());
        break;
    }
}
void GuiRenderer::ensurePortraits()
{
    if (gui->hSprites.empty())
    {
        gui->hSprites = loadSprites(view.content.appPath + "resource/hdgrp.idx", view.content.appPath + "resource/hdgrp.grp", gui->palette);
    }
    gui->hPicAmount = int(gui->hSprites.size());
}
void GuiRenderer::ensureEffects()
{
    if (gui->eSprites.empty())
    {
        gui->eSprites = loadSprites(view.content.appPath + "resource/eft.idx", view.content.appPath + "resource/eft.grp", gui->palette);
    }
    gui->ePicAmount = int(gui->eSprites.size());
}

void GuiRenderer::initialFonts()
{
    if (gui->chineseFont)
    {
        return;
    }
    gui->chineseFont = TTF_OpenFont(checkFileName(view, preferences.chineseFontPath).c_str(), preferences.chineseFontSize);
    gui->englishFont = TTF_OpenFont(checkFileName(view, preferences.englishFontPath).c_str(), preferences.englishFontSize);
    SDL_Color white = { 255, 255, 255, 255 };
    SurfacePtr textOwner(TTF_RenderText_Solid(gui->chineseFont, " ", 1, white), SurfaceDeleter{ });
    SDL_Surface* text = textOwner.get();
    if (text)
    {
        preferences.chineseFontSpaceWidth = text->w;
    }
}

void GuiRenderer::cloudCreateOnSide(int num)
{
    auto& gui = *this->gui;
    if (num < 0 || num >= preferences.cloudAmount)
    {
        return;
    }
    if ((int)gui.cloud.size() <= num)
    {
        gui.cloud.resize(num + 1);
    }
    gui.cloud[num].Picnum = visualRandom() % std::max(1, gui.cPicAmount);
    gui.cloud[num].Shadow = 0;
    gui.cloud[num].Alpha = 10 + visualRandom() % 50;
    gui.cloud[num].mixColor = (uint32_t)(visualRandom() % 256) + ((uint32_t)(visualRandom() % 256) << 8)
        + ((uint32_t)(visualRandom() % 256) << 16) + ((uint32_t)(visualRandom() % 256) << 24);
    gui.cloud[num].mixAlpha = 10 + visualRandom() % 50;
    gui.cloud[num].Positionx = 0;
    gui.cloud[num].Positiony = visualRandom() % 8640;
    gui.cloud[num].Speedx = 1 + visualRandom() % 3;
    gui.cloud[num].Speedy = 0;
}

void GuiRenderer::cloudCreate(int num)
{
    auto& gui = *this->gui;
    cloudCreateOnSide(num);
    if (num >= 0 && num < (int)gui.cloud.size())
    {
        gui.cloud[num].Positionx = visualRandom() % 17280;
    }
}

void GuiRenderer::changeCol()
{

    uint32_t now = SDL_GetTicks();
    if (preferences.nightEffect == 1)
    {
        preferences.nowTime += 0.3;
        if (preferences.nowTime > 1440)
        {
            preferences.nowTime = 0;
        }
        double p = preferences.nowTime / 1440.0;
        if (p > 0.5)
        {
            p = 1.0 - p;
        }
        double p0 = 0.6 + p;
        double p1 = 0.6 + p;
        double p2 = 1.0 - 0.4 / 1.3 + p / 1.3;
        for (int i = 0; i < 256; i++)
        {
            int b = i * 3;
            gui->aCol1[b] = (uint8_t)std::min((int)(gui->aCol2[b] * p0), 63);
            gui->aCol1[b + 1] = (uint8_t)std::min((int)(gui->aCol2[b + 1] * p1), 63);
            gui->aCol1[b + 2] = (uint8_t)std::min((int)(gui->aCol2[b + 2] * p2), 63);
        }
        memcpy(gui->aCol, gui->aCol1, 768);
    }

    int add0 = 0xE0;
    int len = 8;
    int a = now / 200 % len;
    memcpy(gui->aCol + add0 * 3 + a * 3, gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(gui->aCol + add0 * 3, gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);

    add0 = 0xF4;
    len = 9;
    a = now / 200 % len;
    memcpy(gui->aCol + add0 * 3 + a * 3, gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(gui->aCol + add0 * 3, gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);
    refreshPalette();
}

void GuiRenderer::refreshPalette()
{
    if (!gui->palette)
    {
        return;
    }
    SDL_Color colors[256];
    for (int i = 0; i < 256; ++i)
    {
        colors[i] = { uint8_t(gui->aCol[i * 3] * 4), uint8_t(gui->aCol[i * 3 + 1] * 4), uint8_t(gui->aCol[i * 3 + 2] * 4), 255 };
    }
    if (std::memcmp(colors, gui->palette->colors, sizeof(colors)) == 0)
    {
        return;
    }
    SDL_SetPaletteColors(gui->palette, colors, 0, 256);
    gui->mapDirty = true;
}

void GuiRenderer::invalidateMap()
{
    gui->presenter.clear(gui->surfaces().screen);
    gui->mapDirty = true;
}

void GuiRenderer::tic()
{
    auto& gui = *this->gui;
    gui.timerStart = SDL_GetTicksNS();
}

void GuiRenderer::toc()
{
    auto& gui = *this->gui;
    uint64_t now = SDL_GetTicksNS();
    kyslog("toc: %llu ms", (unsigned long long)(now - gui.timerStart) / 1000000);
}

void GuiRenderer::prepareBattleMap(const BattleSceneImage& scene)
{
    if (scene.terrain)
    {
        if (!gui->battleSnapshotPrepared || gui->mapDirty || gui->activeScene >= 0)
        {
            initialBFieldImage(*scene.terrain);
            gui->displayedBattleMap = -1;
            gui->battleSnapshotPrepared = true;
        }
    }
    else if (scene.map >= 0 && (gui->displayedBattleMap != scene.map || gui->mapDirty || gui->activeScene >= 0))
    {
        const int offset = scene.map ? view.content.battleFieldOffsets.at(scene.map - 1) / 2 : 0;
        BattleMapImage map;
        if (offset < 0 || size_t(offset) + sizeof(map) / 2 > view.content.battleFields.size())
        {
            return;
        }
        std::memcpy(map.tiles, view.content.battleFields.data() + offset, sizeof(map.tiles));
        initialBFieldImage(map);
        gui->displayedBattleMap = scene.map;
    }
}

void GuiRenderer::beginBattlePresentation() { gui->battleSnapshotPrepared = false; }
void GuiRenderer::endBattlePresentation()
{
    // Snapshot terrain is valid only for the presentation that supplied it.
    if (gui->battleSnapshotPrepared) gui->mapDirty = true;
    gui->battleSnapshotPrepared = false;
}

void GuiRenderer::advanceSceneAnimation()
{
    ++animation.ambientFrame;
    gui->sceneAnimationDirty |= preferences.sceneAnimationMode != 0;
    changeCol();
}

void GuiRenderer::prepareBattleAssets(const BattleStartedEvent& started)
{
    gui->presenter.clear(gui->surfaces().screen);
    for (auto& sprites : gui->fSprites)
    {
        sprites.clear();
    }
    if (started.progress) gui->bHead.resize(started.scene.actors.size());
    for (size_t actor = 0; actor < started.scene.actors.size(); ++actor)
    {
        const int head = started.scene.actors[actor].role.HeadNum;
        if (started.progress)
        {
            if (!gui->surfaces().headSurface[head]) gui->surfaces().headSurface[head] = loadSurfaceFromFile(std::format("{}head/{}.png", view.content.appPath, head));
            gui->bHead[actor] = gui->surfaces().headSurface[head];
            if (!gui->bHead[actor])
            {
                gui->surfaces().headSurface[head] = gui->bHead[actor] = SDL_CreateSurface(56, 71, SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
                SDL_FillSurfaceRect(gui->bHead[actor], nullptr, 1);
                SDL_SetSurfaceColorKey(gui->bHead[actor], true, 1);
                drawHeadPic(head, 0, 0, gui->bHead[actor]);
            }
        }
        const auto path = std::format("{}fight/fight{:03d}", view.content.appPath, head);
        if (gui->fSprites[head].empty())
        {
            gui->fSprites[head] = loadSprites(path + ".idx", path + ".grp", gui->palette);
        }
    }
}

void GuiRenderer::initializeWindow()
{
    gui->mutex = SDL_CreateMutex();
    gui->initializeVideo();
    gui->initializeFonts();

    // 初始化视频
    srand((unsigned)time(nullptr));
    const auto screenFlag = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    gui->window = SDL_CreateWindow(preferences.title.c_str(), preferences.resolutionX, preferences.resolutionY, screenFlag);
    if (!gui->window) throw std::runtime_error(SDL_GetError());
    if (preferences.cellPhone == 1)
    {
        SDL_SetWindowFullscreen(gui->window, true);
        preferences.fullscreen = 1;
    }
    else if (preferences.fullscreen != 0)
    {
        SDL_SetWindowFullscreen(gui->window, true);
        preferences.fullscreen = 1;
    }
    SDL_GetWindowSize(gui->window, &preferences.resolutionX, &preferences.resolutionY);
    kyslog(std::format("Window size: {}x{}", preferences.resolutionX, preferences.resolutionY).c_str());

    const char* rendererName = "direct3d";
#ifdef _WIN32
    if (preferences.rendererDriverIndex == 1)
    {
        rendererName = "opengl";
    }
    if (preferences.rendererDriverIndex == 2)
    {
        rendererName = "software";
    }
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d,direct3d12,direct3d11,opengl,software");
#elif defined(__EMSCRIPTEN__)
    rendererName = "opengles2";
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,software");
#else
    rendererName = "opengles2";
    if (preferences.rendererDriverIndex == 1)
    {
        rendererName = "opengl";
    }
    if (preferences.rendererDriverIndex == 2)
    {
        rendererName = "software";
    }
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software");
#endif
    gui->renderer = SDL_CreateRenderer(gui->window, rendererName);
    if (!gui->renderer) throw std::runtime_error(SDL_GetError());
    gui->surfaces().screen = SDL_CreateSurface(preferences.centerX * 2, preferences.centerY * 2,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
    if (!gui->surfaces().screen) throw std::runtime_error(SDL_GetError());
    applyRenderScale();
    gui->imageWidth = (36 * 32 + preferences.centerX) * 2;
    gui->imageHeight = (18 * 32 + preferences.centerY) * 2;

    gui->surfaces().mapGround = SDL_CreateSurface(gui->imageWidth, gui->imageHeight, SDL_PIXELFORMAT_ARGB8888);
    if (!gui->surfaces().mapGround)
    {
        throw std::runtime_error(SDL_GetError());
    }
    gui->blockImg.resize(gui->imageWidth * gui->imageHeight, 0);

}

void GuiRenderer::loadVirtualKeys()
{
    gui->surfaces().virtualKeyU = loadSurfaceFromFile(checkFileName(view, "resource/u.png"));
    gui->surfaces().virtualKeyD = loadSurfaceFromFile(checkFileName(view, "resource/d.png"));
    gui->surfaces().virtualKeyL = loadSurfaceFromFile(checkFileName(view, "resource/l.png"));
    gui->surfaces().virtualKeyR = loadSurfaceFromFile(checkFileName(view, "resource/r.png"));
    gui->surfaces().virtualKeyA = loadSurfaceFromFile(checkFileName(view, "resource/a.png"));
    gui->surfaces().virtualKeyB = loadSurfaceFromFile(checkFileName(view, "resource/b.png"));
}

void GuiRenderer::loadInterfaceAssets()
{
    constexpr size_t paletteByteCount = 256 * 3;
    readFileInto(std::as_writable_bytes(std::span{gui->aCol}.first(paletteByteCount)), view.content.appPath + "resource/mmap.col");
    memcpy(gui->aCol1, gui->aCol, 768);
    memcpy(gui->aCol2, gui->aCol, 768);

    gui->surfaces().headSurface.resize(999);
    gui->surfaces().itemSurface.resize(999);

    readTiles();
}

void GuiRenderer::advanceClouds()
{
    for (int i = 0; i < preferences.cloudAmount && i < (int)gui->cloud.size(); i++)
    {
        gui->cloud[i].Positionx += gui->cloud[i].Speedx;
        gui->cloud[i].Positiony += gui->cloud[i].Speedy;
        if (gui->cloud[i].Positionx > 17279 || gui->cloud[i].Positionx < 0 || gui->cloud[i].Positiony > 8639 || gui->cloud[i].Positiony < 0)
        {
            cloudCreateOnSide(i);
        }
    }

}

void GuiRenderer::writePalette(const PaletteWriteEvent& cue)
{
        if (cue.offset >= 0 && cue.offset + 1 < sizeof(gui->aCol))
            for (auto* palette : {gui->aCol, gui->aCol1, gui->aCol2})
                std::memcpy(palette + cue.offset, &cue.value, sizeof(uint16_t));
        refreshPalette();
}

// ---- 贴图绘制包装 ----

void GuiRenderer::drawTitlePic(int num, int px, int py)
{

    if (const char* menuImage = mods::active(view).titleMenuImage(); menuImage && num >= 0 && num <= 3)
    {
        auto& labels = gui->surfaces().titleLabels;
        if (!labels) labels = loadSurfaceFromFile(checkFileName(view, menuImage));
        if (labels && labels->h % 3 == 0)
        {
            SDL_SetSurfaceBlendMode(labels, SDL_BLENDMODE_BLEND);
            SDL_SetSurfaceColorMod(labels, num == 0 ? 195 : 255, num == 0 ? 73 : 115, num == 0 ? 53 : 77);
            for (int row = num == 0 ? 0 : num - 1; row < (num == 0 ? 3 : num); ++row)
            {
                SDL_Rect source = { 0, row * labels->h / 3, labels->w, labels->h / 3 };
                SDL_Rect target = { px, py + (num == 0 ? row * 20 : 0), 84, 20 };
                gui->presenter.blitScaled(labels, &source, gui->surfaces().screen, &target);
            }
            return;
        }
    }
    // 主标题图使用 smp 贴图
    if (num < 0 || num >= int(gui->titleSprites.size()))
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->titleSprites,
        nullptr, nullptr, 0, 0);
}

void GuiRenderer::drawMPic(int num, int px, int py)
{

    drawMPic(num, px, py, 0, 0, 0, 0);
}

void GuiRenderer::drawMPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawMPic(num, px, py, shadow, alpha, mixColor, mixAlpha, 0);
}

void GuiRenderer::drawMPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix)
{

    ensureMapTiles(MapTiles::World);
    if (num < 0 || num >= gui->mPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->mSprites,
        nullptr, nullptr, shadow, alpha,
        nullptr, nullptr, 0, 0, 4096, mixColor, mixAlpha, totalpix);
}

void GuiRenderer::drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh)
{

    drawSPic(num, px, py, xx, yy, xw, yh, 0, 0, 0, 0);
}

void GuiRenderer::drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha)
{

    drawSPic(num, px, py, xx, yy, xw, yh, shadow, alpha, 0, 0);
}

void GuiRenderer::drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->sSprites,
        nullptr, gui->surfaces().screen,
        shadow, alpha, nullptr, nullptr, 0, 0, 0, mixColor, mixAlpha);
}

void GuiRenderer::drawSPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    if (num == 1941)
    {
        num = 0;
        py -= 50;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->sSprites,
        nullptr, nullptr, shadow, alpha,
        (char*)gui->blockImg.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight, depth, mixColor, mixAlpha);
}

void GuiRenderer::initialSPic(int num, int px, int py, SDL_Surface* img,
    char* blockW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->sSprites,
        nullptr, img,
        0, 0, blockW, nullptr, 0, 0, depth, mixColor, mixAlpha);
}

// 带裁剪区域的InitialSPic - 匹配Pascal版 InitialSPic(num, px, py, x, y, w, h, needBlock, depth, temp)
void GuiRenderer::initialSPic(int num, int px, int py, int areaX, int areaY, int areaW, int areaH,
    int needBlock, int depth)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    SDL_Surface* pImg = gui->surfaces().mapGround;
    char* pBlock = (char*)gui->blockImg.data();
    if (!pImg)
    {
        return;
    }
    if (areaX + areaW > gui->imageWidth)
    {
        areaW = gui->imageWidth - areaX - 1;
    }
    if (areaY + areaH > gui->imageHeight)
    {
        areaH = gui->imageHeight - areaY - 1;
    }
    SDL_Rect area = { areaX, areaY, areaW, areaH };
    if (num == 1941)
    {
        num = 0;
        py -= 50;
    }
    if (needBlock != 0)
    {
        drawSprite((const char*)gui->aCol, num, px, py, gui->sSprites,
            (const char*)&area, pImg,
            0, 0, pBlock, nullptr, 0, 0, depth, 0, 0);
    }
    else
    {
        drawSprite((const char*)gui->aCol, num, px, py, gui->sSprites,
            (const char*)&area, pImg,
            0);
    }
}

void GuiRenderer::drawHeadPic(int num, int px, int py)
{

    drawHeadPic(num, px, py, 0, 0, 0, 0, 0);
}

void GuiRenderer::drawHeadPic(int num, int px, int py, SDL_Surface* scr)
{

    if (num < 0 || !scr)
    {
        return;
    }
    std::string str = view.content.appPath + "head/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        auto& cache = gui->surfaces().headSurface;
        if (size_t(num) >= cache.size())
        {
            cache.resize(size_t(num) + 1);
        }
        if (!cache[num])
        {
            cache[num] = loadSurfaceFromFile(str);
        }
        SDL_Surface* image = cache[num];
        if (image)
        {
            SDL_Rect dest = { px, py, image->w, image->h };
            blit(image, nullptr, scr, &dest);
        }
    }
    else
    {
        ensurePortraits();
        if (num >= 0 && num < gui->hPicAmount && !gui->hSprites.empty())
        {
            int ys = gui->hSprites[num].anchorY;
            SDL_Rect area = { 0, 0, scr->w, scr->h };
            drawSprite((const char*)gui->aCol1, num, px, py + ys, gui->hSprites,
                (const char*)&area, scr, 0, 0,
                nullptr, nullptr, 0, 0, 0, 0, 0);
        }
    }
}

void GuiRenderer::drawHeadPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    if (num < 0)
    {
        return;
    }
    std::string str = view.content.appPath + "head/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        auto& cache = gui->surfaces().headSurface;
        if (size_t(num) >= cache.size())
        {
            cache.resize(size_t(num) + 1);
        }
        if (!cache[num])
        {
            cache[num] = loadSurfaceFromFile(str);
        }
        SDL_Surface* image = cache[num];
        if (image)
        {
            SDL_Rect dest = { px, py - 60, image->w, image->h };
            blit(image, nullptr, gui->surfaces().screen, &dest);
        }
    }
    else
    {
        ensurePortraits();
        if (num >= 0 && num < gui->hPicAmount && !gui->hSprites.empty())
        {
            drawSprite((const char*)gui->aCol1, num, px, py, gui->hSprites,
                nullptr, nullptr, shadow, alpha,
                nullptr, nullptr, 0, 0, depth, mixColor, mixAlpha);
        }
    }
}

void GuiRenderer::drawIPic(int num, int px, int py)
{

    drawIPic(num, px, py, 0, 0, 0, 0);
}

void GuiRenderer::drawIPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    if (num < 0)
    {
        return;
    }
    std::string str = view.content.appPath + "item/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        auto& cache = gui->surfaces().itemSurface;
        if (size_t(num) >= cache.size())
        {
            cache.resize(size_t(num) + 1);
        }
        if (!cache[num])
        {
            cache[num] = loadSurfaceFromFile(str);
        }
        SDL_Surface* image = cache[num];
        if (image)
        {
            SDL_Rect dest = { px, py, image->w, image->h };
            blit(image, nullptr, gui->surfaces().screen, &dest);
        }
    }
    else
    {
        drawMPic(view.content.itemBeginPic + num, px, py, shadow, alpha, mixColor, mixAlpha);
    }
}

void GuiRenderer::drawBPic(int num, int px, int py, int shadow)
{

    drawBPic(num, px, py, shadow, 0, 0, 0, 0);
}

void GuiRenderer::drawBPic(int num, int px, int py, int shadow, int alpha)
{

    drawBPic(num, px, py, shadow, alpha, 0, 0, 0);
}

void GuiRenderer::drawBPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawBPic(num, px, py, shadow, alpha, 0, mixColor, mixAlpha);
}

void GuiRenderer::drawBPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Battle);
    // 战斗图使用 WIdx/WPic (wdx/wmp), 严格按Pascal版
    if (num <= 0 || num >= gui->bPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->wSprites,
        nullptr, nullptr,
        shadow, alpha,
        (char*)gui->blockImg.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight,
        depth, mixColor, mixAlpha);
}

void GuiRenderer::initialBPic(int num, int px, int py, SDL_Surface* img,
    char* blockW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Battle);
    if (num <= 0 || num >= gui->bPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->wSprites,
        nullptr, img,
        0, 0, blockW, nullptr, 0, 0, depth, mixColor, mixAlpha);
}

void GuiRenderer::drawEPic(int num, int px, int py)
{

    ensureEffects();
    if (num < 0 || num >= gui->ePicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->eSprites,
        nullptr, nullptr, 0, 0);
}

void GuiRenderer::drawEPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureEffects();
    if (num < 0 || num >= gui->ePicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->eSprites,
        nullptr, gui->surfaces().screen,
        shadow, alpha,
        (char*)gui->blockImg.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight,
        depth, mixColor, mixAlpha);
}

void GuiRenderer::drawFPic(int headnum, int num, int px, int py, int shadow, int alpha)
{

    drawFPic(headnum, num, px, py, shadow, alpha, 0, 0, 0);
}

void GuiRenderer::drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawFPic(headnum, num, px, py, shadow, alpha, 0, mixColor, mixAlpha);
}

void GuiRenderer::drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    if (headnum < 0 || headnum >= 1000)
    {
        return;
    }
    if (gui->fSprites[headnum].empty())
    {
        return;
    }
    if (num < 0 || num >= (int)gui->fSprites[headnum].size())
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->fSprites[headnum],
        nullptr, gui->surfaces().screen,
        shadow, alpha,
        (char*)gui->blockImg.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight,
        depth, mixColor, mixAlpha);
}

void GuiRenderer::drawCPic(int num, int px, int py, int shadow, int alpha)
{

    if (num < 0 || num >= gui->cPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->cSprites,
        nullptr, nullptr, shadow, alpha);
}

void GuiRenderer::drawCPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    if (num < 0 || num >= gui->cPicAmount)
    {
        return;
    }
    drawSprite((const char*)gui->aCol, num, px, py, gui->cSprites,
        nullptr, nullptr, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, mixColor, mixAlpha);
}

// ---- 主绘制调度 ----

void GuiRenderer::redraw()
{
    gui->presenter.clear(gui->surfaces().screen);

    switch (view.state.control.location)
    {
    case 0: drawMMap(); break;
    case 1: drawScene(); break;
    case 2: drawBField(); break;
    case 3:
        gui->presenter.fill(gui->surfaces().screen, nullptr, 0xff000000);
        displayImage("resource/open.png", preferences.openPicPosition.x, preferences.openPicPosition.y);
        drawVirtualKey();
        break;
    case 4:
        gui->presenter.fill(gui->surfaces().screen, nullptr, 0xff000000);
        displayImage("resource/dead.png", preferences.openPicPosition.x, preferences.openPicPosition.y);
        break;
    }
}

void GuiRenderer::repaint()
{
    if (display.painting)
    {
        return;
    }
    display.painting = true;
    struct Reset
    {
        GuiDisplayState& s;
        ~Reset() { s.painting = false; }
    } reset{ display };
    gui->presenter.clear(gui->surfaces().screen);
    if (display.background)
    {
        display.background();
    }
    else
    {
        redraw();
    }
    paintScriptOverlays();
    for (const auto& layer : display.layers)
    {
        layer.paint();
    }
}

void GuiRenderer::paintScriptOverlays()
{
    for (const auto& overlay : display.script)
    {
        std::visit([&](const auto& cue)
            {
                using T = std::decay_t<decltype(cue)>;
                if constexpr (std::is_same_v<T, ScriptTextEvent>)
                {
                    drawShadowText(cue.text, cue.x, cue.y, colColor(cue.foreground), colColor(cue.background));
                }
                else if constexpr (std::is_same_v<T, ScriptRectangleEvent>)
                {
                    drawRectangle(gui->surfaces().screen, cue.x, cue.y, cue.width, cue.height, 0, colColor(255), 50);
                }
                else
                {
                    if (cue.kind == 0)
                    {
                        if (cue.world)
                        {
                            drawMPic(cue.picture / 2, cue.x, cue.y);
                        }
                        else
                        {
                            drawSPic(cue.picture / 2, cue.x, cue.y, 0, 0, screenWidth(), screenHeight());
                        }
                    }
                    else if (cue.kind == 1)
                    {
                        drawHeadPic(cue.picture, cue.x, cue.y);
                    }
                    else if (cue.kind == 2)
                    {
                        displayImage(std::format("{}pic/{}.png", view.content.appPath, cue.picture).c_str(), cue.x, cue.y);
                    }
                }
            },
            overlay);
    }
}

void GuiRenderer::drawMMap()
{

    ensureMapTiles(MapTiles::World);
    if (!gui->surfaces().screen)
    {
        return;
    }
    gui->presenter.fill(gui->surfaces().screen, nullptr, 0);

    const int maxBuild = 2001;
    TBuildInfo BuildArray[2001];
    int k = 0;
    int widthregion = preferences.centerX / 36 + 3;
    int sumregion = preferences.centerY / 9 + 2;

    for (int sum = -sumregion; sum <= sumregion + 15; sum++)
    {
        for (int i = -widthregion; i <= widthregion; i++)
        {
            if (k >= maxBuild)
            {
                break;
            }
            int i1 = view.state.exploration.worldX + i + (sum / 2);
            int i2 = view.state.exploration.worldY - i + (sum - sum / 2);
            TPosition pos = getPositionOnScreen(i1, i2, view.state.exploration.worldX, view.state.exploration.worldY);

            if (i1 >= 0 && i1 < 480 && i2 >= 0 && i2 < 480)
            {
                if (preferences.bigPngTile == 0)
                {
                    drawMPic(view.content.earth[i1][i2] / 2, pos.x, pos.y);
                    if (view.content.surface[i1][i2] > 0)
                    {
                        drawMPic(view.content.surface[i1][i2] / 2, pos.x, pos.y);
                    }
                }

                int num = view.content.building[i1][i2] / 2;
                // 在玩家位置替换为角色图
                if (i1 == view.state.exploration.worldX && i2 == view.state.exploration.worldY)
                {
                    if (view.state.exploration.inShip == 0)
                    {
                        if (animation.mainMapStill == 0)
                        {
                            num = 2501 + view.state.exploration.worldFacing * 7 + animation.mainMapStep;
                        }
                        else
                        {
                            num = 2528 + view.state.exploration.worldFacing * 6 + animation.mainMapStep;
                        }
                    }
                    else
                    {
                        num = 3715 + view.state.exploration.worldFacing * 4 + (animation.mainMapStep + 1) / 2;
                    }
                }

                if (num > 0 && num < gui->mPicAmount)
                {
                    BuildArray[k].x = i1;
                    BuildArray[k].y = i2;
                    BuildArray[k].b = num;

                    // 按Pascal版计算排序深度
                    const auto& sprite = gui->mSprites[num];
                    if (!sprite.surface)
                    {
                        continue;
                    }
                    int width = sprite.surface->w, height = sprite.surface->h;
                    int xoffset = sprite.anchorX, yoffset = sprite.anchorY;
                    BuildArray[k].c = ((i1 + i2) - (width + 35) / 36 - (yoffset - height + 1) / 9) * 1024 + i2;
                    if (i1 == view.state.exploration.worldX && i2 == view.state.exploration.worldY)
                    {
                        BuildArray[k].c = (i1 + i2) * 1024 + i2;
                    }
                    k++;
                }
            }
            else
            {
                drawMPic(0, pos.x, pos.y);
            }
        }
    }

    quickSortB(BuildArray, 0, k - 1);
    for (int i = 0; i < k; i++)
    {
        TPosition pos = getPositionOnScreen(BuildArray[i].x, BuildArray[i].y, view.state.exploration.worldX, view.state.exploration.worldY);
        drawMPic(BuildArray[i].b, pos.x, pos.y);
    }

    if (preferences.showSubsceneName != 0)
    {
        for (int snum = 0; snum < view.state.campaign.sceneAmount; snum++)
        {
            int sx = view.state.campaign.scenes[snum].MainEntranceX1;
            int sy = view.state.campaign.scenes[snum].MainEntranceY1;
            if (sx < 0 || sx >= 480 || sy < 0 || sy >= 480)
            {
                continue;
            }

            TPosition pos = getPositionOnScreen(sx, sy, view.state.exploration.worldX, view.state.exploration.worldY);
            std::string name = cp950toutf8(view.state.campaign.scenes[snum].Name, sizeof(view.state.campaign.scenes[snum].Name));
            if (drawLength(name) <= 0)
            {
                continue;
            }
            int nameWidth = drawLength(name) * 10 + 7;
            int nameX = pos.x - nameWidth / 2 + 18;
            int nameY = pos.y - 26;

            if (nameX + nameWidth < 0 || nameX >= preferences.centerX * 2 || nameY + 28 < 0 || nameY >= preferences.centerY * 2)
            {
                continue;
            }

            drawTextWithRectNoUpdate(name, nameX, nameY, nameWidth, colColor(5), colColor(7));
        }
    }

    drawClouds();
    drawVirtualKey();
}

// ---- 场景绘制 ----

TPosition GuiRenderer::calPosOnImage(int x, int y)
{
    auto& gui = *this->gui;
    TPosition p;
    p.x = -x * 18 + y * 18 + gui.imageWidth / 2;
    p.y = x * 9 + y * 9 + 9 + preferences.centerY;
    return p;
}

TPosition GuiRenderer::calLtPosOnImageByCenter(int cx, int cy)
{
    auto& gui = *this->gui;
    TPosition p;
    p.x = -cx * 18 + cy * 18 + gui.imageWidth / 2 - preferences.centerX;
    p.y = cx * 9 + cy * 9 + 9;
    return p;
}

void GuiRenderer::drawScene()
{
    drawScene(sceneImage());
}

void GuiRenderer::drawScene(const SceneImage& image)
{
    if (gui->activeScene != image.scene || gui->mapDirty)
    {
        initialScene(image, 0);
    }
    else if (gui->sceneAnimationDirty)
    {
        initialScene(image, 1);
    }

    if (image.event < 0)
    {
        drawSceneWithoutRole(image.x, image.y);
        drawRoleOnScene(image, image.x, image.y);
    }
    else
    {
        drawSceneWithoutRole(image.cameraX, image.cameraY);
        if (image.objects[image.event][10] == image.x && image.objects[image.event][9] == image.y)
        {
            if (image.objects[image.event][5] <= 0)
            {
                drawRoleOnScene(image, image.cameraX, image.cameraY);
            }
        }
        else
        {
            drawRoleOnScene(image, image.cameraX, image.cameraY);
        }
    }
    drawVirtualKey();
}

void GuiRenderer::drawSceneWithoutRole()
{

    drawSceneWithoutRole(view.state.exploration.sceneX, view.state.exploration.sceneY);
}

void GuiRenderer::drawSceneWithoutRole(int cx, int cy)
{
    if (!gui->surfaces().mapGround)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(cx, cy);
    loadScenePart(lt.x, lt.y);
}

void GuiRenderer::drawRoleOnScene()
{

    drawRoleOnScene(view.state.exploration.sceneX, view.state.exploration.sceneY);
}

void GuiRenderer::drawRoleOnScene(int cx, int cy)
{
    drawRoleOnScene(sceneImage(), cx, cy);
}

void GuiRenderer::drawRoleOnScene(const SceneImage& image, int cx, int cy)
{

    TPosition pos = getPositionOnScreen(image.x, image.y, cx, cy);
    int pic = image.event < 0 ? view.content.beginWalkPic + image.face * 7 + image.step : image.picture;
    if (pic <= 0)
    {
        pic = view.content.beginWalkPic + image.face * 7 + image.step;
    }
    drawSPic(pic, pos.x, pos.y - image.tiles[4][image.x][image.y], 0, 100, calBlock(image.x, image.y), 0, 0);
}

void GuiRenderer::initialScene()
{

    initialScene(0);
}

void GuiRenderer::initialScene(int onlyvisible)
{
    initialScene(sceneImage(), onlyvisible);
}

void GuiRenderer::initialScene(const SceneImage& image, int onlyvisible)
{
    if (!gui->surfaces().mapGround)
    {
        return;
    }

    SDL_LockMutex(gui->mutex);
    preferences.loadingScene = true;

    // A pending full invalidation also applies to callers requesting a region.
    if (gui->mapDirty || gui->activeScene != image.scene) onlyvisible = 0;
    gui->activeScene = image.scene;
    gui->displayedBattleMap = -1;
    gui->mapDirty = false;
    gui->sceneAnimationDirty = false;
    gui->battleSnapshotPrepared = false;
    int x1 = 0, y1 = 0, w = gui->imageWidth, h = gui->imageHeight;

    if (onlyvisible != 0)
    {
        TPosition lt;
        if (image.event >= 0)
        {
            lt = calLtPosOnImageByCenter(image.cameraX, image.cameraY);
        }
        else
        {
            lt = calLtPosOnImageByCenter(image.x, image.y);
        }
        x1 = lt.x;
        y1 = lt.y;
        w = screenWidth();
        h = screenHeight();
    }

    // Rebuild the changed region from terrain, including cleared pixels and
    // depth. Repainting over the previous object leaves ghosts when it moves.
    SDL_Rect bounds{ 0, 0, gui->imageWidth, gui->imageHeight }, region{ x1, y1, w, h };
    SDL_GetRectIntersection(&bounds, &region, &region);
    SDL_SetSurfaceClipRect(gui->surfaces().mapGround, &region);
    gui->presenter.fill(gui->surfaces().mapGround, &region, 0xff000000);
    for (int x = region.x; x < region.x + region.w; ++x)
    {
        std::fill_n(gui->blockImg.begin() + x * gui->imageHeight + region.y, region.h, 0);
    }
    expandGroundOnImg(gui->surfaces().mapGround, image.tiles[0], true);

    // 先绘制地面层（SData[4] <= 0）
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            if (image.scene >= 0 && image.tiles[4][i1][i2] <= 0)
            {
                int num = image.tiles[0][i1][i2] / 2;
                if (num > 0)
                {
                    TPosition pos = calPosOnImage(i1, i2);
                    initialSPic(num, pos.x, pos.y, x1, y1, w, h, 1, 0);
                }
            }
        }
    }

    // 按对角线顺序绘制建筑层（保证正确遮挡）
    for (int mini = 0; mini < 64; mini++)
    {
        initialSceneOnePosition(image, mini, mini, x1, y1, w, h, calBlock(mini, mini));
        for (int maxi = mini + 1; maxi < 64; maxi++)
        {
            initialSceneOnePosition(image, maxi, mini, x1, y1, w, h, calBlock(maxi, mini));
            initialSceneOnePosition(image, mini, maxi, x1, y1, w, h, calBlock(mini, maxi));
        }
    }

    SDL_SetSurfaceClipRect(gui->surfaces().mapGround, nullptr);
    preferences.loadingScene = false;
    SDL_UnlockMutex(gui->mutex);
}

// 匹配Pascal版: InitialSceneOnePosition(i1, i2, x1, y1, w, h, depth, temp)
void GuiRenderer::initialSceneOnePosition(int x, int y, int x1, int y1, int w, int h, int depth)
{
    initialSceneOnePosition(sceneImage(), x, y, x1, y1, w, h, depth);
}

void GuiRenderer::initialSceneOnePosition(const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth)
{

    if (image.scene < 0)
    {
        return;
    }
    TPosition pos = calPosOnImage(x, y);

    // 地面层（当 SData[4] > 0 时也在此绘制）
    if (image.tiles[4][x][y] > 0)
    {
        int num = image.tiles[0][x][y] / 2;
        initialSPic(num, pos.x, pos.y, x1, y1, w, h, 1, depth);
    }

    // 建筑层1 (偏移 SData[4])
    if (image.tiles[1][x][y] > 0)
    {
        int num = image.tiles[1][x][y] / 2;
        initialSPic(num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth);
    }

    // 建筑层2 (偏移 SData[5])
    if (image.tiles[2][x][y] > 0)
    {
        int num = image.tiles[2][x][y] / 2;
        initialSPic(num, pos.x, pos.y - image.tiles[5][x][y], x1, y1, w, h, 1, depth);
    }

    // 事件图 (偏移 SData[4])
    if (image.tiles[3][x][y] >= 0)
    {
        int eventIdx = image.tiles[3][x][y];
        int num = image.objects[eventIdx][5] / 2;
        if (num > 0)
        {
            if (preferences.sceneAnimationMode == 2)
            {
                initialSPic(num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth);
            }
        }
    }
}

void GuiRenderer::expandGroundOnImg(SDL_Surface* img)
{
    if (view.state.control.location == 1 && view.state.exploration.currentScene >= 0)
        expandGroundOnImg(img, view.state.campaign.sceneTiles[view.state.exploration.currentScene][0], true);
    else if (view.state.control.location == 2)
        expandGroundOnImg(img, view.state.battle.battleField[0], false);
}

void GuiRenderer::expandGroundOnImg(SDL_Surface* img, const int16_t (&ground)[64][64], bool sceneMode)
{

    if (preferences.expandGround == 0 || !img)
    {
        return;
    }

    memset(gui->extendedGround, 0, sizeof(gui->extendedGround));
    for (int x = 0; x <= 63; x++)
    {
        for (int y = 0; y <= 63; y++)
        {
            gui->extendedGround[x][y] = ground[x][y];
        }
    }

    for (int radius = 1; radius <= 31; radius++)
    {
        int left = 31 - radius;
        int right = 32 + radius;
        int top = 31 - radius;
        int bottom = 32 + radius;
        for (int y = top + 1; y < bottom; y++)
        {
            if (gui->extendedGround[left][y] <= 0)
            {
                gui->extendedGround[left][y] = gui->extendedGround[left + 1][y];
            }
            if (gui->extendedGround[right][y] <= 0)
            {
                gui->extendedGround[right][y] = gui->extendedGround[right - 1][y];
            }
        }
        for (int x = left + 1; x < right; x++)
        {
            if (gui->extendedGround[x][top] <= 0)
            {
                gui->extendedGround[x][top] = gui->extendedGround[x][top + 1];
            }
            if (gui->extendedGround[x][bottom] <= 0)
            {
                gui->extendedGround[x][bottom] = gui->extendedGround[x][bottom - 1];
            }
        }
        if (gui->extendedGround[left][top] <= 0)
        {
            gui->extendedGround[left][top] = gui->extendedGround[left + 1][top] > 0 ? gui->extendedGround[left + 1][top] : gui->extendedGround[left][top + 1];
        }
        if (gui->extendedGround[right][top] <= 0)
        {
            gui->extendedGround[right][top] = gui->extendedGround[right - 1][top] > 0 ? gui->extendedGround[right - 1][top] : gui->extendedGround[right][top + 1];
        }
        if (gui->extendedGround[left][bottom] <= 0)
        {
            gui->extendedGround[left][bottom] = gui->extendedGround[left + 1][bottom] > 0 ? gui->extendedGround[left + 1][bottom] : gui->extendedGround[left][bottom - 1];
        }
        if (gui->extendedGround[right][bottom] <= 0)
        {
            gui->extendedGround[right][bottom] = gui->extendedGround[right - 1][bottom] > 0 ? gui->extendedGround[right - 1][bottom] : gui->extendedGround[right][bottom - 1];
        }
    }

    for (int x = 0; x <= 63; x++)
    {
        for (int y = 0; y <= 63; y++)
        {
            TPosition pos = calPosOnImage(x, y);
            int num = gui->extendedGround[x][y] / 2;
            if (sceneMode)
            {
                initialSPic(num, pos.x, pos.y, img, nullptr, 0);
            }
            else if (!sceneMode)
            {
                initialBPic(num, pos.x, pos.y, img, nullptr, 0);
            }
        }
    }
}

void GuiRenderer::loadScenePart(int x1, int y1)
{
    if (!gui->surfaces().mapGround || !gui->surfaces().screen)
    {
        return;
    }
    gui->blockScreen.x = x1;
    gui->blockScreen.y = y1;
    SDL_Rect src = { x1, y1, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    gui->presenter.clear(gui->surfaces().screen);
    blit(gui->surfaces().mapGround, &src, gui->surfaces().screen, &dst);
}

// ---- 战场绘制 ----

// 严格按Pascal版: 遍历64x64地图, 按坐标顺序绘制角色以保证遮挡正确
void GuiRenderer::drawBField(int needProgress)
{

    drawBfieldWithoutRole();
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (view.state.battle.battleField[2][i1][i2] >= 0 && view.state.battle.battleRoles[view.state.battle.battleField[2][i1][i2]].Dead == 0)
            {
                drawRoleOnBfield(i1, i2);
            }
        }
    }
    if (needProgress == 1)
    {
        drawProgress();
    }
    drawVirtualKey();
}

void GuiRenderer::drawBfieldWithoutRole()
{
    if (gui->activeScene >= 0 || gui->mapDirty)
    {
        initialBFieldImage();
    }

    if (!gui->surfaces().mapGround)
    {
        return;
    }
    loadBfieldPart(view.state.battle.battleCursorX, view.state.battle.battleCursorY);
}

// 严格按Pascal版: 按地图坐标(x,y)绘制角色, 包含depth遮挡
void GuiRenderer::drawRoleOnBfield(int x, int y, uint32_t mixColor, int mixAlpha, int alpha_)
{
    if (view.state.battle.battleField[2][x][y] < 0) return;
    const auto actor = view.state.battle.battleRoles[view.state.battle.battleField[2][x][y]];
    drawBattleActorImage({actor, view.state.campaign.roles[actor.rnum]}, x, y, view.state.battle.battleCursorX, view.state.battle.battleCursorY,
        actor.Face, mixColor, mixAlpha, alpha_);
}

void GuiRenderer::drawBattleActorImage(const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor, int mixAlpha, int alpha_)
{
    TPosition pos = getPositionOnScreen(x, y, cameraX, cameraY);
    int depth = calBlock(x, y);
    int headnum = image.role.HeadNum;
    if (preferences.wmp4Pic != 0)
    {
        int pic = view.content.beginBattleRolePic + headnum * 4 + face;
        drawBPic(pic, pos.x, pos.y, 0, alpha_, depth, mixColor, mixAlpha);
    }
    else
    {
        int num = 0;
        for (int i = 0; i < 5; i++)
        {
            if (image.role.AmiFrameNum[i] > 0)
            {
                num = face * image.role.AmiFrameNum[i];
                break;
            }
        }
        drawFPic(headnum, num, pos.x, pos.y, 0, alpha_, depth, mixColor, mixAlpha);
    }
    if (preferences.showBattleHp != 0)
    {
        // HP bar above head
        int maxHP = image.role.MaxHP;
        int curHP = image.role.CurrentHP;
        if (maxHP > 0)
        {
            int hpAlpha = 100 - mixAlpha;
            if (hpAlpha > 0)
            {
                int bx = pos.x - 10, by = pos.y - 52;
                drawRectangleWithoutFrame(gui->surfaces().screen, bx, by, 20, 4, 0, hpAlpha);
                int fw = 20 * curHP / maxHP;
                if (fw < 0)
                {
                    fw = 0;
                }
                if (fw > 20)
                {
                    fw = 20;
                }
                if (fw > 0)
                {
                    uint32_t bc = (image.actor.Team == 0) ? colColor(0x30) : colColor(0x14);
                    drawRectangleWithoutFrame(gui->surfaces().screen, bx, by, fw, 4, bc, hpAlpha);
                }
            }
        }
    }
}

void GuiRenderer::initialBFieldImage()
{
    BattleMapImage map;
    std::memcpy(map.tiles, view.state.battle.battleField, sizeof(map.tiles));
    initialBFieldImage(map);
}

void GuiRenderer::initialBFieldImage(const BattleMapImage& map)
{
    if (!gui->surfaces().mapGround)
    {
        return;
    }
    if (!gui->surfaces().mapBuildings)
    {
        gui->surfaces().mapBuildings = SDL_CreateSurface(gui->imageWidth, gui->imageHeight, SDL_PIXELFORMAT_ARGB8888);
        if (!gui->surfaces().mapBuildings) throw std::runtime_error(SDL_GetError());
    }
    gui->activeScene = -1;
    gui->mapDirty = false;
    gui->battleSnapshotPrepared = false;
    gui->presenter.fill(gui->surfaces().mapGround, nullptr, 0);
    gui->presenter.fill(gui->surfaces().mapBuildings, nullptr, SDL_MapSurfaceRGBA(gui->surfaces().mapBuildings, 0, 0, 0, 1));
    if (!gui->blockImg.empty())
    {
        // Pascal: FillChar($FF) → 每个 int16_t = -1, 表示"无建筑"(最小深度)
        memset(gui->blockImg.data(), 0xFF, gui->blockImg.size() * sizeof(int16_t));
    }
    expandGroundOnImg(gui->surfaces().mapGround, map.tiles[0], false);

    // Pascal: diagonal order for sumi=0..126, i1=63 downto 0, i2=sumi-i1
    for (int sumi = 0; sumi <= 126; sumi++)
    {
        for (int i1 = 63; i1 >= 0; i1--)
        {
            int i2 = sumi - i1;
            if (i2 >= 0 && i2 <= 63)
            {
                initialBFieldPosition(map, i1, i2);
            }
        }
    }
}

void GuiRenderer::initialBFieldPosition(const BattleMapImage& map, int x, int y)
{

    TPosition pos = calPosOnImage(x, y);
    int groundPic = map.tiles[0][x][y] / 2;
    if (preferences.expandGround == 0 && groundPic > 0)
    {
        initialBPic(groundPic, pos.x, pos.y, gui->surfaces().mapGround, nullptr, 0);
    }

    int buildPic = map.tiles[1][x][y] / 2;
    if (buildPic > 0)
    {
        // Pascal: depth = CalBlock(i1, i2), 与DrawRoleOnBfield中角色depth同一尺度
        int depth = calBlock(x, y);
        // Pascal: buildings go to ImgBBuild (needBlock=1)
        initialBPic(buildPic, pos.x, pos.y, gui->surfaces().mapBuildings,
            (char*)gui->blockImg.data(), depth);
    }
}

void GuiRenderer::loadBfieldPart(int cx, int cy, int noBuild)
{
    if (!gui->surfaces().mapGround || !gui->surfaces().screen)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(cx, cy);
    gui->blockScreen.x = lt.x;
    gui->blockScreen.y = lt.y;
    SDL_Rect src = { lt.x, lt.y, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    gui->presenter.clear(gui->surfaces().screen);
    blit(gui->surfaces().mapGround, &src, gui->surfaces().screen, &dst);
    if (noBuild == 0)
    {
        loadBFieldPart2(lt.x, lt.y, 0);
    }
}

void GuiRenderer::loadBFieldPart2(int x, int y, int alpha)
{
    if (!gui->surfaces().mapBuildings || !gui->surfaces().screen)
    {
        return;
    }
    SDL_Rect src = { x, y, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_SetSurfaceAlphaMod(gui->surfaces().mapBuildings, 255 - alpha * 255 / 100);
    blit(gui->surfaces().mapBuildings, &src, gui->surfaces().screen, &dst);
}

void GuiRenderer::drawBattleCursor(const GuiBattleAim& request, int aimX, int aimY)
{

    const auto effect = buildBattleEffectMask(view.state, request.originX, request.originY, aimX, aimY,
        request.area, request.range, request.radius);
    const int step = request.area == 1 || request.area == 2 ? -1 : request.range;
    // Pascal: LoadBfieldPart(x, y, 1) — ground only, no buildings
    TPosition lt = calLtPosOnImageByCenter(request.originX, request.originY);
    int x = lt.x, y = lt.y;
    // Blit ground without building layer
    if (gui->surfaces().mapGround && gui->surfaces().screen)
    {
        gui->blockScreen.x = x;
        gui->blockScreen.y = y;
        SDL_Rect src = { x, y, preferences.centerX * 2, preferences.centerY * 2 };
        SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
        gui->presenter.clear(gui->surfaces().screen);
        blit(gui->surfaces().mapGround, &src, gui->surfaces().screen, &dst);
    }
    // Dim the entire screen
    transBlackScreen();
    // Draw ground tiles: BField[4]>0 gets shadow=1 (highlight), BField[3]>=0 in step range gets shadow=0
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (view.state.battle.battleField[0][i1][i2] > 0)
            {
                TPosition pos = getPositionOnScreen(i1, i2, request.originX, request.originY);
                if (effect.cells[i1][i2] > 0)
                {
                    drawBPic(view.state.battle.battleField[0][i1][i2] / 2, pos.x, pos.y, 1);
                }
                else if (request.selection.distance[i1][i2] >= 0 && abs(i1 - request.originX) + abs(i2 - request.originY) <= step)
                {
                    drawBPic(view.state.battle.battleField[0][i1][i2] / 2, pos.x, pos.y, 0);
                }
            }
        }
    }
    // Overlay building layer with alpha
    loadBFieldPart2(x, y, 35);
    // Draw roles with highlight for enemies in BField[4] area
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            int bnum2 = view.state.battle.battleField[2][i1][i2];
            if (bnum2 >= 0 && view.state.battle.battleRoles[bnum2].Dead == 0)
            {
                uint32_t mixcolor = 0;
                int mixalpha = 0;
                if (view.state.battle.battleRoles[bnum2].Team != view.state.battle.battleRoles[request.actor].Team && effect.cells[i1][i2] > 0)
                {
                    mixcolor = 0xFFFFFFFF;
                    mixalpha = 20;
                }
                TPosition pos = getPositionOnScreen(i1, i2, request.originX, request.originY);
                int depth = calBlock(i1, i2);
                int rnum = view.state.battle.battleRoles[bnum2].rnum;
                int headnum = view.state.campaign.roles[rnum].HeadNum;
                if (preferences.wmp4Pic != 0)
                {
                    drawBPic(headnum * 4 + view.state.battle.battleRoles[bnum2].Face + view.content.beginBattleRolePic,
                        pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                else
                {
                    int num = 0;
                    for (int i = 0; i < 5; i++)
                    {
                        if (view.state.campaign.roles[rnum].AmiFrameNum[i] > 0)
                        {
                            num = view.state.battle.battleRoles[bnum2].Face * view.state.campaign.roles[rnum].AmiFrameNum[i];
                            break;
                        }
                    }
                    drawFPic(headnum, num, pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                if (preferences.showBattleHp != 0)
                {
                    // HP bar above head
                    int maxHP = view.state.campaign.roles[rnum].MaxHP;
                    int curHP = view.state.campaign.roles[rnum].CurrentHP;
                    if (maxHP > 0)
                    {
                        int bx = pos.x - 10, by = pos.y - 52;
                        drawRectangleWithoutFrame(gui->surfaces().screen, bx, by, 20, 4, 0, 100);
                        int fw = 20 * curHP / maxHP;
                        if (fw < 0)
                        {
                            fw = 0;
                        }
                        if (fw > 20)
                        {
                            fw = 20;
                        }
                        if (fw > 0)
                        {
                            uint32_t bc = (view.state.battle.battleRoles[bnum2].Team == 0) ? colColor(0x30) : colColor(0x14);
                            drawRectangleWithoutFrame(gui->surfaces().screen, bx, by, fw, 4, bc, 100);
                        }
                    }
                }
            }
        }
    }
    drawProgress();
    drawVirtualKey();
}

// ---- 云、进度条、虚拟按键 ----

void GuiRenderer::drawClouds()
{

    for (int i = 0; i < preferences.cloudAmount && i < (int)gui->cloud.size(); i++)
    {
        if (gui->cloud[i].Picnum >= 0 && gui->cloud[i].Picnum < gui->cPicAmount)
        {
            int x = gui->cloud[i].Positionx - (-view.state.exploration.worldX * 18 + view.state.exploration.worldY * 18 + 8640 - preferences.centerX);
            int y = gui->cloud[i].Positiony - (view.state.exploration.worldX * 9 + view.state.exploration.worldY * 9 + 9 - preferences.centerY);
            drawCPic(gui->cloud[i].Picnum, x, y, gui->cloud[i].Shadow, gui->cloud[i].Alpha,
                gui->cloud[i].mixColor, gui->cloud[i].mixAlpha);
        }
    }
}

void GuiRenderer::drawProgress()
{
    drawProgress({view.state.battle.battleRoles, static_cast<size_t>(view.state.battle.battleRoleCount)});
}

void GuiRenderer::drawProgress(std::span<const TBattleRole> actors)
{
    drawProgress(actors, view.state.campaign.semiRealTime == 1);
}

void GuiRenderer::drawProgress(std::span<const TBattleRole> actors, bool progressMode)
{

    // 绘制半即时制进度条 - 匹配Pascal版
    if (!progressMode)
    {
        return;
    }
    int x = 50;
    int y = preferences.centerY * 2 - 80;
    drawRectangleWithoutFrame(gui->surfaces().screen, 0, preferences.centerY * 2 - 50, preferences.centerX * 2, 50, 0, 50);
    if ((int)gui->bHead.size() == static_cast<int>(actors.size()) && static_cast<int>(actors.size()) > 0)
    {
        std::vector<int> range(static_cast<int>(actors.size())), p(static_cast<int>(actors.size()));
        for (int i = 0; i < static_cast<int>(actors.size()); i++)
        {
            range[i] = i;
            p[i] = actors[i].RealProgress * 500 / 10000;
        }
        // 冒泡排序: 按进度从高到低
        for (int i = 0; i < static_cast<int>(actors.size()) - 1; i++)
        {
            for (int j = i + 1; j < static_cast<int>(actors.size()); j++)
            {
                if (p[i] <= p[j])
                {
                    std::swap(p[i], p[j]);
                    std::swap(range[i], range[j]);
                }
            }
        }
        for (int i = 0; i < static_cast<int>(actors.size()); i++)
        {
            if (actors[range[i]].Dead == 0)
            {
                SDL_Rect dest = { p[i] + x, y, 0, 0 };
                int bhead = actors[range[i]].BHead;
                if (bhead >= 0 && bhead < (int)gui->bHead.size() && gui->bHead[bhead])
                {
                    blit(gui->bHead[bhead], nullptr, gui->surfaces().screen, &dest);
                }
            }
        }
    }
}

void GuiRenderer::drawVirtualKey()
{
    // Virtual-key drawing is disabled.
}

} // namespace kysppc
