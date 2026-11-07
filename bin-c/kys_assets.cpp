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

void GuiRenderer::readTiles()
{
    auto& game = *this;

    std::string path = game.view.content.appPath;
#ifdef __EMSCRIPTEN__
    game.gui->mIdx = readBinaryVector<int>(path + "resource/mmap.idx");
    game.gui->sIdx = readBinaryVector<int>(path + "resource/sdx");
    game.gui->wIdx = readBinaryVector<int>(path + "resource/wdx");
    game.gui->mPicAmount = (int)game.gui->mIdx.size();
    game.gui->sPicAmount = (int)game.gui->sIdx.size();
    game.gui->bPicAmount = (int)game.gui->wIdx.size();
#else
    loadIdxGrp(path + "resource/mmap.idx", path + "resource/mmap.grp", game.gui->mIdx, game.gui->mPic);
    game.gui->mPicAmount = (int)game.gui->mIdx.size();
    loadIdxGrp(path + "resource/sdx", path + "resource/smp", game.gui->sIdx, game.gui->sPic);
    game.gui->sPicAmount = (int)game.gui->sIdx.size();
    loadIdxGrp(path + "resource/wdx", path + "resource/wmp", game.gui->wIdx, game.gui->wPic);
    game.gui->bPicAmount = (int)game.gui->wIdx.size();
#endif
#ifndef __EMSCRIPTEN__
    loadIdxGrp(path + "resource/eft.idx", path + "resource/eft.grp", game.gui->eIdx, game.gui->ePic);
    game.gui->ePicAmount = (int)game.gui->eIdx.size();
    loadIdxGrp(path + "resource/cloud.idx", path + "resource/cloud.grp", game.gui->cIdx, game.gui->cPic);
    game.gui->cPicAmount = (int)game.gui->cIdx.size();
    loadIdxGrp(path + "resource/hdgrp.idx", path + "resource/hdgrp.grp", game.gui->hIdx, game.gui->hPic);
    game.gui->hPicAmount = (int)game.gui->hIdx.size();
#else
    game.gui->cIdx = readBinaryVector<int>(path + "resource/cloud.idx");
    game.gui->cPicAmount = static_cast<int>(game.gui->cIdx.size());
#endif
    loadIdxGrp(path + "resource/title.idx", path + "resource/title.grp", game.gui->titleIdx, game.gui->titlePic);

    // Browser builds load each fighter when the battle needs it.
#ifndef __EMSCRIPTEN__
    // 战斗图
    for (int i = 0; i < 1000; i++)
    {
        std::string fidx = path + std::format("fight/fight{:03d}.idx", i);
        std::string fgrp = path + std::format("fight/fight{:03d}.grp", i);
        if (filefunc::fileExist(fidx))
        {
            loadIdxGrp(fidx, fgrp, game.gui->fIdx[i], game.gui->fPic[i]);
        }
    }
#endif
}

void GuiRenderer::ensureMapTiles(MapTiles tiles)
{
    auto& game = *this;
#ifdef __EMSCRIPTEN__
    switch (tiles)
    {
    case MapTiles::World:
        if (game.gui->mPic.empty())
        {
            webLoading("正在准备大地图…");
            game.gui->mPic = readBinaryVector<uint8_t>(game.view.content.appPath + "resource/mmap.grp");
            loadIdxGrp(game.view.content.appPath + "resource/cloud.idx", game.view.content.appPath + "resource/cloud.grp", game.gui->cIdx, game.gui->cPic);
        }
        break;
    case MapTiles::Scene:
        if (game.gui->sPic.empty())
        {
            webLoading("正在准备场景…");
            game.gui->sPic = readBinaryVector<uint8_t>(game.view.content.appPath + "resource/smp");
        }
        break;
    case MapTiles::Battle:
        if (game.gui->wPic.empty())
        {
            webLoading("正在准备战斗…");
            game.gui->wPic = readBinaryVector<uint8_t>(game.view.content.appPath + "resource/wmp");
        }
        break;
    }
#endif
}

void GuiRenderer::ensurePortraits()
{
    auto& game = *this;
#ifdef __EMSCRIPTEN__
    if (game.gui->hPic.empty())
    {
        game.gui->hPicAmount = loadIdxGrp(game.view.content.appPath + "resource/hdgrp.idx", game.view.content.appPath + "resource/hdgrp.grp", game.gui->hIdx, game.gui->hPic);
    }
#endif
}

void GuiRenderer::ensureEffects()
{
    auto& game = *this;
#ifdef __EMSCRIPTEN__
    if (game.gui->ePic.empty())
    {
        game.gui->ePicAmount = loadIdxGrp(game.view.content.appPath + "resource/eft.idx", game.view.content.appPath + "resource/eft.grp", game.gui->eIdx, game.gui->ePic);
    }
#endif
}

void GuiRenderer::initialFonts()
{
    auto& game = *this;
    if (game.gui->chineseFont)
    {
        return;
    }
    game.gui->chineseFont = TTF_OpenFont(checkFileName(game.view, game.gui->chineseFontPath).c_str(), game.gui->chineseFontSize);
    game.gui->englishFont = TTF_OpenFont(checkFileName(game.view, game.gui->englishFontPath).c_str(), game.gui->englishFontSize);
    SDL_Color white = { 255, 255, 255, 255 };
    SurfacePtr textOwner(TTF_RenderText_Solid(game.gui->chineseFont, " ", 1, white), SurfaceDeleter{&game.gui->presenter});
    SDL_Surface* text = textOwner.get();
    if (text)
    {
        game.gui->chineseFontSpaceWidth = text->w;
    }
}


} // namespace kysppc
