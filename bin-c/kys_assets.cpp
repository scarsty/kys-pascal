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
#include <ctime>
#include <stdexcept>
#include "kys_gui_utils.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 文件读取 ----

SDL_Surface* loadSurfaceFromFile(const std::string& filename)
{
#ifdef __EMSCRIPTEN__
    return IMG_Load(filename.c_str());
#else
    return SDL_LoadSurface(filename.c_str());
#endif
}

SDL_Surface* loadSurfaceFromMem(const char* p, int len)
{
    SDL_IOStream* io = SDL_IOFromMem((void*)p, len);
    if (!io)
    {
        return nullptr;
    }
#ifdef __EMSCRIPTEN__
    SDL_Surface* s = IMG_Load_IO(io, true);
#else
    SDL_Surface* s = SDL_LoadSurface_IO(io, true);
#endif
    return s;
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
#ifndef __EMSCRIPTEN__
    ensureMapTiles(MapTiles::World);
    ensureMapTiles(MapTiles::Scene);
    ensureMapTiles(MapTiles::Battle);
    ensureEffects();
    ensurePortraits();
#endif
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
#ifndef __EMSCRIPTEN__
    initialFonts();
#endif

    // 初始化视频
    srand((unsigned)time(nullptr));
    uint32_t screenFlag = SDL_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
    screenFlag |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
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
    gui->surfaces().mapBuildings = SDL_CreateSurface(gui->imageWidth, gui->imageHeight,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
    if (!gui->surfaces().mapBuildings)
    {
        throw std::runtime_error(SDL_GetError());
    }

    gui->blockImg.resize(gui->imageWidth * gui->imageHeight, 0);

}

void GuiRenderer::loadVirtualKeys()
{
    gui->surfaces().virtualKeyU = SDL_LoadSurface(checkFileName(view, "resource/u.png").c_str());
    gui->surfaces().virtualKeyD = SDL_LoadSurface(checkFileName(view, "resource/d.png").c_str());
    gui->surfaces().virtualKeyL = SDL_LoadSurface(checkFileName(view, "resource/l.png").c_str());
    gui->surfaces().virtualKeyR = SDL_LoadSurface(checkFileName(view, "resource/r.png").c_str());
    gui->surfaces().virtualKeyA = SDL_LoadSurface(checkFileName(view, "resource/a.png").c_str());
    gui->surfaces().virtualKeyB = SDL_LoadSurface(checkFileName(view, "resource/b.png").c_str());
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

} // namespace kysppc
