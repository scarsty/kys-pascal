#include "kys_battle_gui.h"
#include "kys_gui_context.h"
#include "kys_presentation.h"
#include "kys_frontend.h"
#include "kys_presenter.h"
// kys_draw.cpp - 高层绘图实现
// 对应 kys_draw.pas

#include "filefunc.h"
#include "kys_draw.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "mods/mod.h"
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace kysppc
{

// ---- 贴图绘制包装 ----

void drawTitlePic(GuiContext& game, int num, int px, int py)
{

#ifdef __EMSCRIPTEN__
    if (const char* menuImage = mods::active(game.view).titleMenuImage(); menuImage && num >= 0 && num <= 3)
    {
        auto& labels = game.gui->surfaces().titleLabels;
        if (!labels) labels = loadSurfaceFromFile(checkFileName(game.view, menuImage));
        if (labels && labels->h % 3 == 0)
        {
            SDL_SetSurfaceBlendMode(labels, SDL_BLENDMODE_BLEND);
            SDL_SetSurfaceColorMod(labels, num == 0 ? 195 : 255, num == 0 ? 73 : 115, num == 0 ? 53 : 77);
            for (int row = num == 0 ? 0 : num - 1; row < (num == 0 ? 3 : num); ++row)
            {
                SDL_Rect source = { 0, row * labels->h / 3, labels->w, labels->h / 3 };
                SDL_Rect target = { px, py + (num == 0 ? row * 20 : 0), 84, 20 };
                game.gui->presenter.blitScaled(labels, &source, game.gui->surfaces().screen, &target);
            }
            return;
        }
    }
#endif
    // 主标题图使用 smp 贴图
    if (num < 0 || num >= game.gui->sPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->titleIdx.data(), game.gui->titlePic.data(),
        nullptr, nullptr, 0, 0, 0, 0, 0);
}

void drawMPic(GuiContext& game, int num, int px, int py)
{

    drawMPic(game, num, px, py, 0, 0, 0, 0);
}

void drawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawMPic(game, num, px, py, shadow, alpha, mixColor, mixAlpha, 0);
}

void drawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix)
{

    ensureMapTiles(game, MapTiles::World);
    if (num < 0 || num >= game.gui->mPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->mIdx.data(), game.gui->mPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, 4096, mixColor, mixAlpha, totalpix);
}

void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh)
{

    drawSPic(game, num, px, py, xx, yy, xw, yh, 0, 0, 0, 0);
}

void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha)
{

    drawSPic(game, num, px, py, xx, yy, xw, yh, shadow, alpha, 0, 0);
}

void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(game, MapTiles::Scene);
    if (num < 0 || num >= game.gui->sPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->sIdx.data(), game.gui->sPic.data(),
        nullptr, game.gui->surfaces().screen, screenWidth(*game.gui), screenHeight(*game.gui), game.gui->surfaces().screen->pitch,
        shadow, alpha, nullptr, nullptr, 0, 0, 0, 0, mixColor, mixAlpha);
}

void drawSPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(game, MapTiles::Scene);
    if (num < 0 || num >= game.gui->sPicAmount)
    {
        return;
    }
    if (num == 1941)
    {
        num = 0;
        py -= 50;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->sIdx.data(), game.gui->sPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha,
        (char*)game.gui->blockImg.data(), (const char*)&game.gui->blockScreen,
        game.gui->imageWidth, game.gui->imageHeight, (int)sizeof(int16_t), depth, mixColor, mixAlpha);
}

void initialSPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI,
    char* blockW, int widthW, int heightW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(game, MapTiles::Scene);
    if (num < 0 || num >= game.gui->sPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->sIdx.data(), game.gui->sPic.data(),
        nullptr, img, widthI, heightI, (int)sizeof(int16_t),
        0, 0, blockW, nullptr, widthW, heightW, 0, depth, mixColor, mixAlpha);
}

// 带裁剪区域的InitialSPic - 匹配Pascal版 InitialSPic(num, px, py, x, y, w, h, needBlock, depth, temp)
void initialSPic(GuiContext& game, int num, int px, int py, int areaX, int areaY, int areaW, int areaH,
    int needBlock, int depth, int temp)
{

    ensureMapTiles(game, MapTiles::Scene);
    if (num < 0 || num >= game.gui->sPicAmount)
    {
        return;
    }
    SDL_Surface* pImg = (temp == 0) ? game.gui->surfaces().imgScene : game.gui->surfaces().imgSceneBack;
    char* pBlock = (temp == 0) ? (char*)game.gui->blockImg.data() : (char*)game.gui->blockImg2.data();
    if (!pImg)
    {
        return;
    }
    if (areaX + areaW > game.gui->imageWidth)
    {
        areaW = game.gui->imageWidth - areaX - 1;
    }
    if (areaY + areaH > game.gui->imageHeight)
    {
        areaH = game.gui->imageHeight - areaY - 1;
    }
    SDL_Rect area = { areaX, areaY, areaW, areaH };
    if (num == 1941)
    {
        num = 0;
        py -= 50;
    }
    if (needBlock != 0)
    {
        drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->sIdx.data(), game.gui->sPic.data(),
            (const char*)&area, pImg, game.gui->imageWidth, game.gui->imageHeight, (int)sizeof(int16_t),
            0, 0, pBlock, nullptr, 0, 0, 0, depth, 0, 0);
    }
    else
    {
        drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->sIdx.data(), game.gui->sPic.data(),
            (const char*)&area, pImg, game.gui->imageWidth, game.gui->imageHeight, (int)sizeof(int16_t),
            0);
    }
}

void drawHeadPic(GuiContext& game, int num, int px, int py)
{

    drawHeadPic(game, num, px, py, 0, 0, 0, 0, 0);
}

void drawHeadPic(GuiContext& game, int num, int px, int py, SDL_Surface* scr)
{

    if (num < 0 || !scr)
    {
        return;
    }
    std::string str = game.view.content.appPath + "head/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        SurfacePtr temporary(nullptr, SurfaceDeleter{&game.gui->presenter});
        SDL_Surface* image = (num < (int)game.gui->surfaces().headSurface.size()) ? game.gui->surfaces().headSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)game.gui->surfaces().headSurface.size())
                game.gui->surfaces().headSurface[num] = temporary.release();
        }
        if (image)
        {
            SDL_Rect dest = { px, py, image->w, image->h };
            game.gui->presenter.blit(image, nullptr, scr, &dest);
        }
    }
    else
    {
        ensurePortraits(game);
        if (num >= 0 && num < game.gui->hPicAmount && !game.gui->hPic.empty())
        {
            int offset = (num > 0) ? game.gui->hIdx[num - 1] : 0;
            int16_t ys = *(const int16_t*)(&game.gui->hPic[offset + 6]);
            SDL_Rect area = { 0, 0, scr->w, scr->h };
            drawRle8Pic(game, (const char*)game.gui->aCol1, num, px, py + ys, game.gui->hIdx.data(), game.gui->hPic.data(),
                (const char*)&area, scr, scr->w, scr->h, 0, 0, 0,
                nullptr, nullptr, 0, 0, 0, 0, 0, 0);
        }
    }
}

void drawHeadPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    if (num < 0)
    {
        return;
    }
    std::string str = game.view.content.appPath + "head/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        SurfacePtr temporary(nullptr, SurfaceDeleter{&game.gui->presenter});
        SDL_Surface* image = (num < (int)game.gui->surfaces().headSurface.size()) ? game.gui->surfaces().headSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)game.gui->surfaces().headSurface.size())
                game.gui->surfaces().headSurface[num] = temporary.release();
        }
        if (image)
        {
            SDL_Rect dest = { px, py - 60, image->w, image->h };
            game.gui->presenter.blit(image, nullptr, game.gui->surfaces().screen, &dest);
        }
    }
    else
    {
        ensurePortraits(game);
        if (num >= 0 && num < game.gui->hPicAmount && !game.gui->hPic.empty())
        {
            drawRle8Pic(game, (const char*)game.gui->aCol1, num, px, py, game.gui->hIdx.data(), game.gui->hPic.data(),
                nullptr, nullptr, 0, 0, 0, shadow, alpha,
                nullptr, nullptr, 0, 0, 0, depth, mixColor, mixAlpha);
        }
    }
}

void drawIPic(GuiContext& game, int num, int px, int py)
{

    drawIPic(game, num, px, py, 0, 0, 0, 0);
}

void drawIPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    if (num < 0)
    {
        return;
    }
    std::string str = game.view.content.appPath + "item/" + std::to_string(num) + ".png";
    if (filefunc::fileExist(str))
    {
        SurfacePtr temporary(nullptr, SurfaceDeleter{&game.gui->presenter});
        SDL_Surface* image = (num < (int)game.gui->surfaces().itemSurface.size()) ? game.gui->surfaces().itemSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)game.gui->surfaces().itemSurface.size())
                game.gui->surfaces().itemSurface[num] = temporary.release();
        }
        if (image)
        {
            SDL_Rect dest = { px, py, image->w, image->h };
            game.gui->presenter.blit(image, nullptr, game.gui->surfaces().screen, &dest);
        }
    }
    else
    {
        drawMPic(game, game.view.content.itemBeginPic + num, px, py, shadow, alpha, mixColor, mixAlpha);
    }
}

void drawBPic(GuiContext& game, int num, int px, int py, int shadow)
{

    drawBPic(game, num, px, py, shadow, 0, 0, 0, 0);
}

void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha)
{

    drawBPic(game, num, px, py, shadow, alpha, 0, 0, 0);
}

void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawBPic(game, num, px, py, shadow, alpha, 0, mixColor, mixAlpha);
}

void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(game, MapTiles::Battle);
    // 战斗图使用 WIdx/WPic (wdx/wmp), 严格按Pascal版
    if (num <= 0 || num >= game.gui->bPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->wIdx.data(), game.gui->wPic.data(),
        nullptr, nullptr, 0, 0, 0,
        shadow, alpha,
        (char*)game.gui->blockImg2.data(), (const char*)&game.gui->blockScreen,
        game.gui->imageWidth, game.gui->imageHeight, sizeof(int16_t),
        depth, mixColor, mixAlpha);
}

void initialBPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI,
    char* blockW, int widthW, int heightW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(game, MapTiles::Battle);
    if (num <= 0 || num >= game.gui->bPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->wIdx.data(), game.gui->wPic.data(),
        nullptr, img, widthI, heightI, (int)sizeof(int16_t),
        0, 0, blockW, nullptr, widthW, heightW, 0, depth, mixColor, mixAlpha);
}

void drawEPic(GuiContext& game, int num, int px, int py)
{

    ensureEffects(game);
    if (num < 0 || num >= game.gui->ePicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->eIdx.data(), game.gui->ePic.data(),
        nullptr, nullptr, 0, 0, 0, 0, 0);
}

void drawEPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureEffects(game);
    if (num < 0 || num >= game.gui->ePicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->eIdx.data(), game.gui->ePic.data(),
        nullptr, game.gui->surfaces().screen, screenWidth(*game.gui), screenHeight(*game.gui), game.gui->surfaces().screen->pitch,
        shadow, alpha,
        (char*)game.gui->blockImg2.data(), (const char*)&game.gui->blockScreen,
        game.gui->imageWidth, game.gui->imageHeight, sizeof(int16_t),
        depth, mixColor, mixAlpha);
}

void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha)
{

    drawFPic(game, headnum, num, px, py, shadow, alpha, 0, 0, 0);
}

void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    drawFPic(game, headnum, num, px, py, shadow, alpha, 0, mixColor, mixAlpha);
}

void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    if (headnum < 0 || headnum >= 1000)
    {
        return;
    }
    if (game.gui->fPic[headnum].empty())
    {
        return;
    }
    if (num < 0 || num >= (int)game.gui->fIdx[headnum].size())
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->fIdx[headnum].data(), game.gui->fPic[headnum].data(),
        nullptr, game.gui->surfaces().screen, screenWidth(*game.gui), screenHeight(*game.gui), game.gui->surfaces().screen->pitch,
        shadow, alpha,
        (char*)game.gui->blockImg2.data(), (const char*)&game.gui->blockScreen,
        game.gui->imageWidth, game.gui->imageHeight, sizeof(int16_t),
        depth, mixColor, mixAlpha);
}

void drawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha)
{

    if (num < 0 || num >= game.gui->cPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->cIdx.data(), game.gui->cPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha);
}

void drawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    if (num < 0 || num >= game.gui->cPicAmount)
    {
        return;
    }
    drawRle8Pic(game, (const char*)game.gui->aCol, num, px, py, game.gui->cIdx.data(), game.gui->cPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, 0, mixColor, mixAlpha);
}

void getPicSize(int num, const int* pidx, const uint8_t* ppic, int& w, int& h, int& xs, int& ys)
{
    w = 0;
    h = 0;
    xs = 0;
    ys = 0;
    if (!pidx || !ppic || num < 0)
    {
        return;
    }
    int offset = (num == 0) ? 0 : pidx[num - 1];
    const uint8_t* p = ppic + offset;
    w = *(int16_t*)(p);
    h = *(int16_t*)(p + 2);
    xs = *(int16_t*)(p + 4);
    ys = *(int16_t*)(p + 6);
}

// ---- 主绘制调度 ----

void redraw(GuiContext& game)
{

    switch (game.view.state.location)
    {
    case 0: drawMMap(game); break;
    case 1: drawScene(game); break;
    case 2: drawBField(game); break;
    case 3:
        game.gui->presenter.fill(game.gui->surfaces().screen, nullptr, 0xff000000);
        displayImage(game, "resource/open.png", game.gui->openPicPosition.x, game.gui->openPicPosition.y);
        drawVirtualKey(game);
        break;
    case 4:
        game.gui->presenter.fill(game.gui->surfaces().screen, nullptr, 0xff000000);
        displayImage(game, "resource/dead.png", game.gui->openPicPosition.x, game.gui->openPicPosition.y);
        break;
    }
}

void recordFreshScreen(GuiContext& game, int x, int y, int w, int h)
{

    if (!game.gui->surfaces().screen || !game.gui->surfaces().freshScreen)
    {
        return;
    }
    if (w == 0)
    {
        w = screenWidth(*game.gui);
    }
    if (h == 0)
    {
        h = screenHeight(*game.gui);
    }
    SDL_Rect r = { x, y, w, h };
    game.gui->presenter.blit(game.gui->surfaces().screen, &r, game.gui->surfaces().freshScreen, &r);
}

void loadFreshScreen(GuiContext& game, int x, int y, int w, int h)
{

    if (!game.gui->surfaces().screen || !game.gui->surfaces().freshScreen)
    {
        return;
    }
    if (w == 0)
    {
        w = screenWidth(*game.gui);
    }
    if (h == 0)
    {
        h = screenHeight(*game.gui);
    }
    SDL_Rect r = { x, y, w, h };
    game.gui->presenter.blit(game.gui->surfaces().freshScreen, &r, game.gui->surfaces().screen, &r);
}

// ---- 大地图绘制 ----

WorldMapOverview::WorldMapOverview(int width, int height)
{
    scale = std::max(0.01f, std::min((width - 32.0f) / 958.0f, (height - 32.0f) / 479.0f));
    originX = width / 2.0f;
    originY = (height - 479 * scale) / 2.0f;
}

TPosition WorldMapOverview::screenPosition(int x, int y) const
{
    return { (int)std::lround(originX + (y - x) * scale),
        (int)std::lround(originY + (x + y) * scale / 2) };
}

TPosition WorldMapOverview::mapPosition(float x, float y) const
{
    float difference = (x - originX) / scale;
    float sum = (y - originY) * 2 / scale;
    return { (int)std::lround((sum - difference) / 2),
        (int)std::lround((sum + difference) / 2) };
}

void WorldMapOverview::draw(GuiContext& game) const
{
    ensureMapTiles(game, MapTiles::World);
    // The overview is a single raster layer. Decode each terrain color once,
    // independently of the full-size sprite's offsets and clipping.
    std::vector<uint32_t> colors(game.gui->mIdx.size(), 0);
    auto terrainColor = [&](int num)
    {
        if (num < 0 || num >= (int)colors.size())
        {
            return uint32_t{ 0xFF000000 };
        }
        auto& color = colors[num];
        if (color != 0)
        {
            return color;
        }
        color = 0xFF000000;
        size_t offset = num == 0 ? 0 : game.gui->mIdx[num - 1];
        size_t end = std::min<size_t>(game.gui->mIdx[num], game.gui->mPic.size());
        if (offset + 8 > end)
        {
            return color;
        }
        for (size_t row = offset + 8; row < end;)
        {
            size_t length = game.gui->mPic[row++];
            size_t next = std::min(row + length, end);
            while (row + 2 <= next)
            {
                row++;    // transparent run
                int count = game.gui->mPic[row++];
                if (count > 0 && row + count <= next)
                {
                    int index = game.gui->mPic[row] * 3;
                    color = SDL_MapSurfaceRGB(game.gui->surfaces().screen, game.gui->aCol[index] * 4, game.gui->aCol[index + 1] * 4, game.gui->aCol[index + 2] * 4);
                    return color;
                }
            }
            row = next;
        }
        return color;
    };

    game.gui->presenter.clear(game.gui->surfaces().screen);
    for (int y = 0; y < game.gui->surfaces().screen->h; y++)
    {
        auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(game.gui->surfaces().screen->pixels) + y * game.gui->surfaces().screen->pitch);
        for (int x = 0; x < game.gui->surfaces().screen->w; x++)
        {
            auto tile = mapPosition((float)x, (float)y);
            if (tile.x >= 0 && tile.x < 480 && tile.y >= 0 && tile.y < 480)
            {
                row[x] = terrainColor(game.view.content.earth[tile.x][tile.y] / 2);
            }
        }
    }
}

void drawMMap(GuiContext& game)
{

    ensureMapTiles(game, MapTiles::World);
    if (!game.gui->surfaces().screen)
    {
        return;
    }
    game.gui->presenter.fill(game.gui->surfaces().screen, nullptr, 0);

    const int maxBuild = 2001;
    TBuildInfo BuildArray[2001];
    int k = 0;
    int widthregion = game.gui->centerX / 36 + 3;
    int sumregion = game.gui->centerY / 9 + 2;

    for (int sum = -sumregion; sum <= sumregion + 15; sum++)
    {
        for (int i = -widthregion; i <= widthregion; i++)
        {
            if (k >= maxBuild)
            {
                break;
            }
            int i1 = game.view.state.worldX + i + (sum / 2);
            int i2 = game.view.state.worldY - i + (sum - sum / 2);
            TPosition pos = getPositionOnScreen(*game.gui, i1, i2, game.view.state.worldX, game.view.state.worldY);

            if (i1 >= 0 && i1 < 480 && i2 >= 0 && i2 < 480)
            {
                if (game.gui->bigPngTile == 0)
                {
                    drawMPic(game, game.view.content.earth[i1][i2] / 2, pos.x, pos.y);
                    if (game.view.content.surface[i1][i2] > 0)
                    {
                        drawMPic(game, game.view.content.surface[i1][i2] / 2, pos.x, pos.y);
                    }
                }

                int num = game.view.content.building[i1][i2] / 2;
                // 在玩家位置替换为角色图
                if (i1 == game.view.state.worldX && i2 == game.view.state.worldY)
                {
                    if (game.view.state.inShip == 0)
                    {
                        if (game.mainMapStill == 0)
                        {
                            num = 2501 + game.view.state.worldFacing * 7 + game.mainMapStep;
                        }
                        else
                        {
                            num = 2528 + game.view.state.worldFacing * 6 + game.mainMapStep;
                        }
                    }
                    else
                    {
                        num = 3715 + game.view.state.worldFacing * 4 + (game.mainMapStep + 1) / 2;
                    }
                }

                if (num > 0 && num < game.gui->mPicAmount)
                {
                    BuildArray[k].x = i1;
                    BuildArray[k].y = i2;
                    BuildArray[k].b = num;

                    // 按Pascal版计算排序深度
                    int16_t width = *(int16_t*)(&game.gui->mPic[game.gui->mIdx[num - 1]]);
                    int16_t height = *(int16_t*)(&game.gui->mPic[game.gui->mIdx[num - 1] + 2]);
                    int16_t xoffset = *(int16_t*)(&game.gui->mPic[game.gui->mIdx[num - 1] + 4]);
                    int16_t yoffset = *(int16_t*)(&game.gui->mPic[game.gui->mIdx[num - 1] + 6]);
                    BuildArray[k].c = ((i1 + i2) - (width + 35) / 36 - (yoffset - height + 1) / 9) * 1024 + i2;
                    if (i1 == game.view.state.worldX && i2 == game.view.state.worldY)
                    {
                        BuildArray[k].c = (i1 + i2) * 1024 + i2;
                    }
                    k++;
                }
            }
            else
            {
                drawMPic(game, 0, pos.x, pos.y);
            }
        }
    }

    quickSortB(BuildArray, 0, k - 1);
    for (int i = 0; i < k; i++)
    {
        TPosition pos = getPositionOnScreen(*game.gui, BuildArray[i].x, BuildArray[i].y, game.view.state.worldX, game.view.state.worldY);
        drawMPic(game, BuildArray[i].b, pos.x, pos.y);
    }

    if (game.gui->showSubsceneName != 0)
    {
        for (int snum = 0; snum < game.view.state.sceneAmount; snum++)
        {
            int sx = game.view.state.scenes[snum].MainEntranceX1;
            int sy = game.view.state.scenes[snum].MainEntranceY1;
            if (sx < 0 || sx >= 480 || sy < 0 || sy >= 480)
            {
                continue;
            }

            TPosition pos = getPositionOnScreen(*game.gui, sx, sy, game.view.state.worldX, game.view.state.worldY);
            std::string name = cp950toutf8(game.view.state.scenes[snum].Name, sizeof(game.view.state.scenes[snum].Name));
            if (drawLength(name) <= 0)
            {
                continue;
            }
            int nameWidth = drawLength(name) * 10 + 7;
            int nameX = pos.x - nameWidth / 2 + 18;
            int nameY = pos.y - 26;

            if (nameX + nameWidth < 0 || nameX >= game.gui->centerX * 2 || nameY + 28 < 0 || nameY >= game.gui->centerY * 2)
            {
                continue;
            }

            drawTextWithRectNoUpdate(game, name, nameX, nameY, nameWidth, colColor(game, 5), colColor(game, 7));
        }
    }

    drawClouds(game);
    drawVirtualKey(game);
}

// ---- 场景绘制 ----

TPosition calPosOnImage(GuiResources& gui, int x, int y)
{
    TPosition p;
    p.x = -x * 18 + y * 18 + gui.imageWidth / 2;
    p.y = x * 9 + y * 9 + 9 + gui.centerY;
    return p;
}

TPosition calLtPosOnImageByCenter(GuiResources& gui, int cx, int cy)
{
    TPosition p;
    p.x = -cx * 18 + cy * 18 + gui.imageWidth / 2 - gui.centerX;
    p.y = cx * 9 + cy * 9 + 9;
    return p;
}

void drawScene(GuiContext& game) { drawScene(game, game.sceneImage()); }

void drawScene(GuiContext& game, const SceneImage& image)
{

    if (image.event < 0)
    {
        drawSceneWithoutRole(game, image.x, image.y);
        drawRoleOnScene(game, image, image.x, image.y);
    }
    else
    {
        drawSceneWithoutRole(game, image.cameraX, image.cameraY);
        if (image.objects[image.event][10] == image.x && image.objects[image.event][9] == image.y)
        {
            if (image.objects[image.event][5] <= 0)
            {
                drawRoleOnScene(game, image, image.cameraX, image.cameraY);
            }
        }
        else
        {
            drawRoleOnScene(game, image, image.cameraX, image.cameraY);
        }
    }
    drawVirtualKey(game);
}

void drawSceneWithoutRole(GuiContext& game)
{

    drawSceneWithoutRole(game, game.view.state.sceneX, game.view.state.sceneY);
}

void drawSceneWithoutRole(GuiContext& game, int cx, int cy)
{

    if (!game.gui->surfaces().imgScene)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(*game.gui, cx, cy);
    loadScenePart(game, lt.x, lt.y);
}

void drawRoleOnScene(GuiContext& game)
{

    drawRoleOnScene(game, game.view.state.sceneX, game.view.state.sceneY);
}

void drawRoleOnScene(GuiContext& game, int cx, int cy) { drawRoleOnScene(game, game.sceneImage(), cx, cy); }

void drawRoleOnScene(GuiContext& game, const SceneImage& image, int cx, int cy)
{

    TPosition pos = getPositionOnScreen(*game.gui, image.x, image.y, cx, cy);
    int pic = image.event < 0 ? game.view.content.beginWalkPic + image.face * 7 + image.step : image.picture;
    if (pic <= 0)
    {
        pic = game.view.content.beginWalkPic + image.face * 7 + image.step;
    }
    drawSPic(game, pic, pos.x, pos.y - image.tiles[4][image.x][image.y], 0, 100, calBlock(image.x, image.y), 0, 0);
}

void initialScene(GuiContext& game)
{

    initialScene(game, 0);
}

void initialScene(GuiContext& game, int onlyvisible) { initialScene(game, game.sceneImage(), onlyvisible); }

void initialScene(GuiContext& game, const SceneImage& image, int onlyvisible)
{

    if (!game.gui->surfaces().imgScene)
    {
        return;
    }

#ifdef __EMSCRIPTEN__
    if (onlyvisible == 0)
    {
        webLoading("正在准备场景…");
    }
#endif
    SDL_LockMutex(game.gui->mutex);
    game.gui->loadingScene = true;

    int x1 = 0, y1 = 0, w = game.gui->imageWidth, h = game.gui->imageHeight;

    if (onlyvisible == 0)
    {
        game.gui->presenter.fill(game.gui->surfaces().imgScene, nullptr, 0xFF000000);
        if (game.gui->surfaces().imgSceneBack)
        {
            game.gui->presenter.fill(game.gui->surfaces().imgSceneBack, nullptr, 1);
        }
        expandGroundOnImg(game, game.gui->surfaces().imgScene, game.gui->imageWidth, game.gui->imageHeight, image.tiles[0], true);
    }
    else
    {
        TPosition lt;
        if (image.event >= 0)
        {
            lt = calLtPosOnImageByCenter(*game.gui, image.cameraX, image.cameraY);
        }
        else
        {
            lt = calLtPosOnImageByCenter(*game.gui, image.x, image.y);
        }
        x1 = lt.x;
        y1 = lt.y;
        w = screenWidth(*game.gui);
        h = screenHeight(*game.gui);
    }

    int onback = (onlyvisible > 0 && image.scene >= 0) ? 1 : 0;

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
                    TPosition pos = calPosOnImage(*game.gui, i1, i2);
                    initialSPic(game, num, pos.x, pos.y, x1, y1, w, h, 1, 0, onback);
                }
            }
        }
    }

    // 按对角线顺序绘制建筑层（保证正确遮挡）
    for (int mini = 0; mini < 64; mini++)
    {
        initialSceneOnePosition(game, image, mini, mini, x1, y1, w, h, calBlock(mini, mini), onback);
        for (int maxi = mini + 1; maxi < 64; maxi++)
        {
            initialSceneOnePosition(game, image, maxi, mini, x1, y1, w, h, calBlock(maxi, mini), onback);
            initialSceneOnePosition(game, image, mini, maxi, x1, y1, w, h, calBlock(mini, maxi), onback);
        }
    }

    if (onlyvisible > 0 && image.scene >= 0 && x1 >= 0 && y1 >= 0)
    {
        // 遮挡值仅更新主角附近的即可
        TPosition spos = calPosOnImage(*game.gui, image.x, image.y);
        int bx = spos.x - 36;
        int by = spos.y - 100;
        for (int i1 = bx; i1 <= bx + 72; i1++)
        {
            if (i1 >= 0 && i1 < game.gui->imageWidth)
            {
                int num = i1 * game.gui->imageHeight + by;
                if (by >= 0 && num >= 0 && num + 200 <= (int)game.gui->blockImg.size())
                {
                    memcpy(&game.gui->blockImg[num], &game.gui->blockImg2[num], 200 * sizeof(int16_t));
                }
            }
        }
        // 将ImgSceneBack的可见区域拷贝到ImgScene
        if (game.gui->surfaces().imgSceneBack)
        {
            SDL_Rect rect = { x1, y1, w, h };
            game.gui->presenter.blit(game.gui->surfaces().imgSceneBack, &rect, game.gui->surfaces().imgScene, &rect);
        }
    }

    game.gui->loadingScene = false;
    SDL_UnlockMutex(game.gui->mutex);
}

// 匹配Pascal版: InitialSceneOnePosition(i1, i2, x1, y1, w, h, depth, temp)
void initialSceneOnePosition(GuiContext& game, int x, int y, int x1, int y1, int w, int h, int depth, int temp) { initialSceneOnePosition(game, game.sceneImage(), x, y, x1, y1, w, h, depth, temp); }

void initialSceneOnePosition(GuiContext& game, const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp)
{

    if (image.scene < 0)
    {
        return;
    }
    TPosition pos = calPosOnImage(*game.gui, x, y);

    // 地面层（当 SData[4] > 0 时也在此绘制）
    if (image.tiles[4][x][y] > 0)
    {
        int num = image.tiles[0][x][y] / 2;
        initialSPic(game, num, pos.x, pos.y, x1, y1, w, h, 1, depth, temp);
    }

    // 建筑层1 (偏移 SData[4])
    if (image.tiles[1][x][y] > 0)
    {
        int num = image.tiles[1][x][y] / 2;
        initialSPic(game, num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth, temp);
    }

    // 建筑层2 (偏移 SData[5])
    if (image.tiles[2][x][y] > 0)
    {
        int num = image.tiles[2][x][y] / 2;
        initialSPic(game, num, pos.x, pos.y - image.tiles[5][x][y], x1, y1, w, h, 1, depth, temp);
    }

    // 事件图 (偏移 SData[4])
    if (image.tiles[3][x][y] >= 0)
    {
        int eventIdx = image.tiles[3][x][y];
        int num = image.objects[eventIdx][5] / 2;
        if (num > 0)
        {
            if (game.gui->sceneAnimationMode == 2)
            {
                initialSPic(game, num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth, temp);
            }
        }
    }
}

int calBlock(int x, int y)
{
    return 128 * (x + y) + y;
}

void expandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH)
{
    if (game.view.state.location == 1 && game.view.state.currentScene >= 0)
        expandGroundOnImg(game, img, imgW, imgH, game.view.state.sceneTiles[game.view.state.currentScene][0], true);
    else if (game.view.state.location == 2)
        expandGroundOnImg(game, img, imgW, imgH, game.view.state.battleField[0], false);
}

void expandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode)
{

    if (game.gui->expandGround == 0 || !img)
    {
        return;
    }

    memset(game.gui->extendedGround, 0, sizeof(game.gui->extendedGround));
    for (int x = 0; x <= 63; x++)
    {
        for (int y = 0; y <= 63; y++)
        {
            game.gui->extendedGround[x][y] = ground[x][y];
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
            if (game.gui->extendedGround[left][y] <= 0)
            {
                game.gui->extendedGround[left][y] = game.gui->extendedGround[left + 1][y];
            }
            if (game.gui->extendedGround[right][y] <= 0)
            {
                game.gui->extendedGround[right][y] = game.gui->extendedGround[right - 1][y];
            }
        }
        for (int x = left + 1; x < right; x++)
        {
            if (game.gui->extendedGround[x][top] <= 0)
            {
                game.gui->extendedGround[x][top] = game.gui->extendedGround[x][top + 1];
            }
            if (game.gui->extendedGround[x][bottom] <= 0)
            {
                game.gui->extendedGround[x][bottom] = game.gui->extendedGround[x][bottom - 1];
            }
        }
        if (game.gui->extendedGround[left][top] <= 0)
        {
            game.gui->extendedGround[left][top] = game.gui->extendedGround[left + 1][top] > 0 ? game.gui->extendedGround[left + 1][top] : game.gui->extendedGround[left][top + 1];
        }
        if (game.gui->extendedGround[right][top] <= 0)
        {
            game.gui->extendedGround[right][top] = game.gui->extendedGround[right - 1][top] > 0 ? game.gui->extendedGround[right - 1][top] : game.gui->extendedGround[right][top + 1];
        }
        if (game.gui->extendedGround[left][bottom] <= 0)
        {
            game.gui->extendedGround[left][bottom] = game.gui->extendedGround[left + 1][bottom] > 0 ? game.gui->extendedGround[left + 1][bottom] : game.gui->extendedGround[left][bottom - 1];
        }
        if (game.gui->extendedGround[right][bottom] <= 0)
        {
            game.gui->extendedGround[right][bottom] = game.gui->extendedGround[right - 1][bottom] > 0 ? game.gui->extendedGround[right - 1][bottom] : game.gui->extendedGround[right][bottom - 1];
        }
    }

    for (int x = 0; x <= 63; x++)
    {
        for (int y = 0; y <= 63; y++)
        {
            TPosition pos = calPosOnImage(*game.gui, x, y);
            int num = game.gui->extendedGround[x][y] / 2;
            if (sceneMode)
            {
                initialSPic(game, num, pos.x, pos.y, img, imgW, imgH, nullptr, 0, 0, 0);
            }
            else if (!sceneMode)
            {
                initialBPic(game, num, pos.x, pos.y, img, imgW, imgH, nullptr, 0, 0, 0);
            }
        }
    }
}

void loadScenePart(GuiContext& game, int x1, int y1)
{

    if (!game.gui->surfaces().imgScene || !game.gui->surfaces().screen)
    {
        return;
    }
    game.gui->blockScreen.x = x1;
    game.gui->blockScreen.y = y1;
    SDL_Rect src = { x1, y1, game.gui->centerX * 2, game.gui->centerY * 2 };
    SDL_Rect dst = { 0, 0, game.gui->centerX * 2, game.gui->centerY * 2 };
    game.gui->presenter.clear(game.gui->surfaces().screen);
    game.gui->presenter.blit(game.gui->surfaces().imgScene, &src, game.gui->surfaces().screen, &dst);
}

// ---- 战场绘制 ----

// 严格按Pascal版: 遍历64x64地图, 按坐标顺序绘制角色以保证遮挡正确
void drawBField(GuiContext& game, int needProgress)
{

    drawBfieldWithoutRole(game);
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (game.view.state.battleField[2][i1][i2] >= 0 && game.view.state.battleRoles[game.view.state.battleField[2][i1][i2]].Dead == 0)
            {
                drawRoleOnBfield(game, i1, i2);
            }
        }
    }
    if (needProgress == 1)
    {
        drawProgress(game);
    }
    drawVirtualKey(game);
}

void drawBfieldWithoutRole(GuiContext& game)
{

    if (!game.gui->surfaces().imgBField)
    {
        return;
    }
    loadBfieldPart(game, game.view.state.battleCursorX, game.view.state.battleCursorY);
}

// 严格按Pascal版: 按地图坐标(x,y)绘制角色, 包含depth遮挡
void drawRoleOnBfield(GuiContext& game, int x, int y, uint32_t mixColor, int mixAlpha, int alpha_)
{
    if (game.view.state.battleField[2][x][y] < 0) return;
    const auto actor = game.view.state.battleRoles[game.view.state.battleField[2][x][y]];
    drawBattleActorImage(game, {actor, game.view.state.roles[actor.rnum]}, x, y, game.view.state.battleCursorX, game.view.state.battleCursorY,
        actor.Face, mixColor, mixAlpha, alpha_);
}

void drawBattleActorImage(GuiContext& game, const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor, int mixAlpha, int alpha_)
{
    TPosition pos = getPositionOnScreen(*game.gui, x, y, cameraX, cameraY);
    int depth = calBlock(x, y);
    int headnum = image.role.HeadNum;
    if (game.gui->wmp4Pic != 0)
    {
        int pic = game.view.content.beginBattleRolePic + headnum * 4 + face;
        drawBPic(game, pic, pos.x, pos.y, 0, alpha_, depth, mixColor, mixAlpha);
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
        drawFPic(game, headnum, num, pos.x, pos.y, 0, alpha_, depth, mixColor, mixAlpha);
    }
    if (game.gui->showBattleHp != 0)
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
                drawRectangleWithoutFrame(game, game.gui->surfaces().screen, bx, by, 20, 4, 0, hpAlpha);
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
                    uint32_t bc = (image.actor.Team == 0) ? colColor(game, 0x30) : colColor(game, 0x14);
                    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, bx, by, fw, 4, bc, hpAlpha);
                }
            }
        }
    }
}

void initialBFieldImage(GuiContext& game)
{
    BattleMapImage map;
    std::memcpy(map.tiles, game.view.state.battleField, sizeof(map.tiles));
    initialBFieldImage(game, map);
}

void initialBFieldImage(GuiContext& game, const BattleMapImage& map)
{

    if (!game.gui->surfaces().imgBField)
    {
        return;
    }
    game.gui->presenter.fill(game.gui->surfaces().imgBField, nullptr, 0);
    if (game.gui->surfaces().imgBBuild)
    {
        game.gui->presenter.fill(game.gui->surfaces().imgBBuild, nullptr, SDL_MapSurfaceRGBA(game.gui->surfaces().imgBBuild, 0, 0, 0, 1));
    }
    if (!game.gui->blockImg2.empty())
    {
        // Pascal: FillChar($FF) → 每个 int16_t = -1, 表示"无建筑"(最小深度)
        memset(game.gui->blockImg2.data(), 0xFF, game.gui->blockImg2.size() * sizeof(int16_t));
    }
    expandGroundOnImg(game, game.gui->surfaces().imgBField, game.gui->imageWidth, game.gui->imageHeight, map.tiles[0], false);

    // Pascal: diagonal order for sumi=0..126, i1=63 downto 0, i2=sumi-i1
    for (int sumi = 0; sumi <= 126; sumi++)
    {
        for (int i1 = 63; i1 >= 0; i1--)
        {
            int i2 = sumi - i1;
            if (i2 >= 0 && i2 <= 63)
            {
                initialBFieldPosition(game, map, i1, i2);
            }
        }
    }
}

void initialBFieldPosition(GuiContext& game, const BattleMapImage& map, int x, int y)
{

    TPosition pos = calPosOnImage(*game.gui, x, y);
    int groundPic = map.tiles[0][x][y] / 2;
    if (game.gui->expandGround == 0 && groundPic > 0)
    {
        initialBPic(game, groundPic, pos.x, pos.y, game.gui->surfaces().imgBField, game.gui->imageWidth, game.gui->imageHeight, nullptr, 0, 0, 0);
    }

    int buildPic = map.tiles[1][x][y] / 2;
    if (buildPic > 0)
    {
        // Pascal: depth = CalBlock(i1, i2), 与DrawRoleOnBfield中角色depth同一尺度
        int depth = calBlock(x, y);
        // Pascal: buildings go to ImgBBuild (needBlock=1)
        initialBPic(game, buildPic, pos.x, pos.y, game.gui->surfaces().imgBBuild, game.gui->imageWidth, game.gui->imageHeight,
            (char*)game.gui->blockImg2.data(), game.gui->imageWidth, game.gui->imageHeight, depth);
    }
}

void loadBfieldPart(GuiContext& game, int cx, int cy, int noBuild)
{

    if (!game.gui->surfaces().imgBField || !game.gui->surfaces().screen)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(*game.gui, cx, cy);
    game.gui->blockScreen.x = lt.x;
    game.gui->blockScreen.y = lt.y;
    SDL_Rect src = { lt.x, lt.y, game.gui->centerX * 2, game.gui->centerY * 2 };
    SDL_Rect dst = { 0, 0, game.gui->centerX * 2, game.gui->centerY * 2 };
    game.gui->presenter.clear(game.gui->surfaces().screen);
    game.gui->presenter.blit(game.gui->surfaces().imgBField, &src, game.gui->surfaces().screen, &dst);
    if (noBuild == 0)
    {
        loadBFieldPart2(game, lt.x, lt.y, 0);
    }
}

void loadBFieldPart2(GuiContext& game, int x, int y, int alpha)
{

    if (!game.gui->surfaces().imgBBuild || !game.gui->surfaces().screen)
    {
        return;
    }
    SDL_Rect src = { x, y, game.gui->centerX * 2, game.gui->centerY * 2 };
    SDL_Rect dst = { 0, 0, game.gui->centerX * 2, game.gui->centerY * 2 };
    SDL_SetSurfaceAlphaMod(game.gui->surfaces().imgBBuild, 255 - alpha * 255 / 100);
    game.gui->presenter.blit(game.gui->surfaces().imgBBuild, &src, game.gui->surfaces().screen, &dst);
}

void drawBattleCursor(GuiContext& game, const GuiBattleAim& request, int aimX, int aimY)
{

    const auto effect = buildBattleEffectMask(game.view.state, request.originX, request.originY, aimX, aimY,
        request.area, request.range, request.radius);
    const int step = request.area == 1 || request.area == 2 ? -1 : request.range;
    // Pascal: LoadBfieldPart(x, y, 1) — ground only, no buildings
    TPosition lt = calLtPosOnImageByCenter(*game.gui, request.originX, request.originY);
    int x = lt.x, y = lt.y;
    // Blit ground without building layer
    if (game.gui->surfaces().imgBField && game.gui->surfaces().screen)
    {
        game.gui->blockScreen.x = x;
        game.gui->blockScreen.y = y;
        SDL_Rect src = { x, y, game.gui->centerX * 2, game.gui->centerY * 2 };
        SDL_Rect dst = { 0, 0, game.gui->centerX * 2, game.gui->centerY * 2 };
        game.gui->presenter.clear(game.gui->surfaces().screen);
        game.gui->presenter.blit(game.gui->surfaces().imgBField, &src, game.gui->surfaces().screen, &dst);
    }
    // Dim the entire screen
    transBlackScreen(game);
    // Draw ground tiles: BField[4]>0 gets shadow=1 (highlight), BField[3]>=0 in step range gets shadow=0
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (game.view.state.battleField[0][i1][i2] > 0)
            {
                TPosition pos = getPositionOnScreen(*game.gui, i1, i2, request.originX, request.originY);
                if (effect.cells[i1][i2] > 0)
                {
                    drawBPic(game, game.view.state.battleField[0][i1][i2] / 2, pos.x, pos.y, 1);
                }
                else if (request.selection.distance[i1][i2] >= 0 && abs(i1 - request.originX) + abs(i2 - request.originY) <= step)
                {
                    drawBPic(game, game.view.state.battleField[0][i1][i2] / 2, pos.x, pos.y, 0);
                }
            }
        }
    }
    // Overlay building layer with alpha
    loadBFieldPart2(game, x, y, 35);
    // Draw roles with highlight for enemies in BField[4] area
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            int bnum2 = game.view.state.battleField[2][i1][i2];
            if (bnum2 >= 0 && game.view.state.battleRoles[bnum2].Dead == 0)
            {
                uint32_t mixcolor = 0;
                int mixalpha = 0;
                if (game.view.state.battleRoles[bnum2].Team != game.view.state.battleRoles[request.actor].Team && effect.cells[i1][i2] > 0)
                {
                    mixcolor = 0xFFFFFFFF;
                    mixalpha = 20;
                }
                TPosition pos = getPositionOnScreen(*game.gui, i1, i2, request.originX, request.originY);
                int depth = calBlock(i1, i2);
                int rnum = game.view.state.battleRoles[bnum2].rnum;
                int headnum = game.view.state.roles[rnum].HeadNum;
                if (game.gui->wmp4Pic != 0)
                {
                    drawBPic(game, headnum * 4 + game.view.state.battleRoles[bnum2].Face + game.view.content.beginBattleRolePic,
                        pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                else
                {
                    int num = 0;
                    for (int i = 0; i < 5; i++)
                    {
                        if (game.view.state.roles[rnum].AmiFrameNum[i] > 0)
                        {
                            num = game.view.state.battleRoles[bnum2].Face * game.view.state.roles[rnum].AmiFrameNum[i];
                            break;
                        }
                    }
                    drawFPic(game, headnum, num, pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                if (game.gui->showBattleHp != 0)
                {
                    // HP bar above head
                    int maxHP = game.view.state.roles[rnum].MaxHP;
                    int curHP = game.view.state.roles[rnum].CurrentHP;
                    if (maxHP > 0)
                    {
                        int bx = pos.x - 10, by = pos.y - 52;
                        drawRectangleWithoutFrame(game, game.gui->surfaces().screen, bx, by, 20, 4, 0, 100);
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
                            uint32_t bc = (game.view.state.battleRoles[bnum2].Team == 0) ? colColor(game, 0x30) : colColor(game, 0x14);
                            drawRectangleWithoutFrame(game, game.gui->surfaces().screen, bx, by, fw, 4, bc, 100);
                        }
                    }
                }
            }
        }
    }
    drawProgress(game);
    drawVirtualKey(game);
}

// ---- 云、进度条、虚拟按键 ----

void drawClouds(GuiContext& game)
{

    for (int i = 0; i < game.gui->cloudAmount && i < (int)game.gui->cloud.size(); i++)
    {
        if (game.gui->cloud[i].Picnum >= 0 && game.gui->cloud[i].Picnum < game.gui->cPicAmount)
        {
            int x = game.gui->cloud[i].Positionx - (-game.view.state.worldX * 18 + game.view.state.worldY * 18 + 8640 - game.gui->centerX);
            int y = game.gui->cloud[i].Positiony - (game.view.state.worldX * 9 + game.view.state.worldY * 9 + 9 - game.gui->centerY);
            drawCPic(game, game.gui->cloud[i].Picnum, x, y, game.gui->cloud[i].Shadow, game.gui->cloud[i].Alpha,
                game.gui->cloud[i].mixColor, game.gui->cloud[i].mixAlpha);
        }
    }
}

void drawProgress(GuiContext& game)
{
    drawProgress(game, {game.view.state.battleRoles, static_cast<size_t>(game.view.state.battleRoleCount)});
}

void drawProgress(GuiContext& game, std::span<const TBattleRole> actors) { drawProgress(game, actors, game.view.state.semiRealTime == 1); }

void drawProgress(GuiContext& game, std::span<const TBattleRole> actors, bool progressMode)
{

    // 绘制半即时制进度条 - 匹配Pascal版
    if (!progressMode)
    {
        return;
    }
    int x = 50;
    int y = game.gui->centerY * 2 - 80;
    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, game.gui->centerY * 2 - 50, game.gui->centerX * 2, 50, 0, 50);
    if ((int)game.gui->bHead.size() == static_cast<int>(actors.size()) && static_cast<int>(actors.size()) > 0)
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
                if (bhead >= 0 && bhead < (int)game.gui->bHead.size() && game.gui->bHead[bhead])
                {
                    game.gui->presenter.blit(game.gui->bHead[bhead], nullptr, game.gui->surfaces().screen, &dest);
                }
            }
        }
    }
}

void drawVirtualKey(GuiContext& game)
{

    return;
    if (game.gui->showVirtualKey == 0)
    {
        return;
    }

    if (!game.gui->surfaces().screen || screenWidth(*game.gui) <= 0 || screenHeight(*game.gui) <= 0)
    {
        return;
    }

    int mx = 0, my = 0;
    getMouseState(*game.gui, mx, my);
    int alphaU = 128;
    int alphaL = 128;
    int alphaD = 128;
    int alphaR = 128;
    int alphaA = 128;
    int alphaB = 128;

    uint32_t key;
    inVirtualKey(*game.gui, mx, my, key);
    //kyslog("VirtualKey: key=%u, mx=%d, my=%d", key, mx, my);
    if (key == SDLK_UP)
    {
        alphaU = 192;
    }
    else if (key == SDLK_DOWN)
    {
        alphaD = 192;
    }
    else if (key == SDLK_LEFT)
    {
        alphaL = 192;
    }
    else if (key == SDLK_RIGHT)
    {
        alphaR = 192;
    }
    if (inReturn(*game.gui, mx, my))
    {
        alphaA = 192;
    }
    if (inEscape(*game.gui, mx, my))
    {
        alphaB = 192;
    }

    auto blitKey = [&](SDL_Surface* surf, int x, int y, int alpha)
    {
        if (!surf)
        {
            return;
        }
        SDL_SetSurfaceAlphaMod(surf, (uint8_t)std::clamp(alpha, 0, 255));
        SDL_Rect rect = { x, y, 0, 0 };
        game.gui->presenter.blit(surf, nullptr, game.gui->surfaces().screen, &rect);
    };

    blitKey(game.gui->surfaces().virtualKeyU, game.gui->virtualCrossX, game.gui->virtualCrossY, alphaU);
    blitKey(game.gui->surfaces().virtualKeyL, game.gui->virtualCrossX - game.gui->virtualKeySize, game.gui->virtualCrossY + game.gui->virtualKeySize, alphaL);
    blitKey(game.gui->surfaces().virtualKeyD, game.gui->virtualCrossX, game.gui->virtualCrossY + game.gui->virtualKeySize * 2, alphaD);
    blitKey(game.gui->surfaces().virtualKeyR, game.gui->virtualCrossX + game.gui->virtualKeySize, game.gui->virtualCrossY + game.gui->virtualKeySize, alphaR);
    blitKey(game.gui->surfaces().virtualKeyA, game.gui->virtualAx, game.gui->virtualAy, alphaA);
    blitKey(game.gui->surfaces().virtualKeyB, game.gui->virtualBx, game.gui->virtualBy, alphaB);
}

} // namespace kysppc
