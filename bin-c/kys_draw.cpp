#include "kys_gui_resources.h"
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

void GuiRenderer::drawTitlePic(int num, int px, int py)
{

#ifdef __EMSCRIPTEN__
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
#endif
    // 主标题图使用 smp 贴图
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->titleIdx.data(), gui->titlePic.data(),
        nullptr, nullptr, 0, 0, 0, 0, 0);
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
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->mIdx.data(), gui->mPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, 4096, mixColor, mixAlpha, totalpix);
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
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->sIdx.data(), gui->sPic.data(),
        nullptr, gui->surfaces().screen, screenWidth(), screenHeight(), gui->surfaces().screen->pitch,
        shadow, alpha, nullptr, nullptr, 0, 0, 0, 0, mixColor, mixAlpha);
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
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->sIdx.data(), gui->sPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha,
        (char*)gui->blockImg.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight, (int)sizeof(int16_t), depth, mixColor, mixAlpha);
}

void GuiRenderer::initialSPic(int num, int px, int py, SDL_Surface* img, int widthI, int heightI,
    char* blockW, int widthW, int heightW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->sIdx.data(), gui->sPic.data(),
        nullptr, img, widthI, heightI, (int)sizeof(int16_t),
        0, 0, blockW, nullptr, widthW, heightW, 0, depth, mixColor, mixAlpha);
}

// 带裁剪区域的InitialSPic - 匹配Pascal版 InitialSPic(num, px, py, x, y, w, h, needBlock, depth, temp)
void GuiRenderer::initialSPic(int num, int px, int py, int areaX, int areaY, int areaW, int areaH,
    int needBlock, int depth, int temp)
{

    ensureMapTiles(MapTiles::Scene);
    if (num < 0 || num >= gui->sPicAmount)
    {
        return;
    }
    SDL_Surface* pImg = (temp == 0) ? gui->surfaces().imgScene : gui->surfaces().imgSceneBack;
    char* pBlock = (temp == 0) ? (char*)gui->blockImg.data() : (char*)gui->blockImg2.data();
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
        drawRle8Pic((const char*)gui->aCol, num, px, py, gui->sIdx.data(), gui->sPic.data(),
            (const char*)&area, pImg, gui->imageWidth, gui->imageHeight, (int)sizeof(int16_t),
            0, 0, pBlock, nullptr, 0, 0, 0, depth, 0, 0);
    }
    else
    {
        drawRle8Pic((const char*)gui->aCol, num, px, py, gui->sIdx.data(), gui->sPic.data(),
            (const char*)&area, pImg, gui->imageWidth, gui->imageHeight, (int)sizeof(int16_t),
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
        SurfacePtr temporary(nullptr, SurfaceDeleter{&gui->presenter});
        SDL_Surface* image = (num < (int)gui->surfaces().headSurface.size()) ? gui->surfaces().headSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)gui->surfaces().headSurface.size())
                gui->surfaces().headSurface[num] = temporary.release();
        }
        if (image)
        {
            SDL_Rect dest = { px, py, image->w, image->h };
            blit(image, nullptr, scr, &dest);
        }
    }
    else
    {
        ensurePortraits();
        if (num >= 0 && num < gui->hPicAmount && !gui->hPic.empty())
        {
            int offset = (num > 0) ? gui->hIdx[num - 1] : 0;
            int16_t ys = *(const int16_t*)(&gui->hPic[offset + 6]);
            SDL_Rect area = { 0, 0, scr->w, scr->h };
            drawRle8Pic((const char*)gui->aCol1, num, px, py + ys, gui->hIdx.data(), gui->hPic.data(),
                (const char*)&area, scr, scr->w, scr->h, 0, 0, 0,
                nullptr, nullptr, 0, 0, 0, 0, 0, 0);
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
        SurfacePtr temporary(nullptr, SurfaceDeleter{&gui->presenter});
        SDL_Surface* image = (num < (int)gui->surfaces().headSurface.size()) ? gui->surfaces().headSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)gui->surfaces().headSurface.size())
                gui->surfaces().headSurface[num] = temporary.release();
        }
        if (image)
        {
            SDL_Rect dest = { px, py - 60, image->w, image->h };
            blit(image, nullptr, gui->surfaces().screen, &dest);
        }
    }
    else
    {
        ensurePortraits();
        if (num >= 0 && num < gui->hPicAmount && !gui->hPic.empty())
        {
            drawRle8Pic((const char*)gui->aCol1, num, px, py, gui->hIdx.data(), gui->hPic.data(),
                nullptr, nullptr, 0, 0, 0, shadow, alpha,
                nullptr, nullptr, 0, 0, 0, depth, mixColor, mixAlpha);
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
        SurfacePtr temporary(nullptr, SurfaceDeleter{&gui->presenter});
        SDL_Surface* image = (num < (int)gui->surfaces().itemSurface.size()) ? gui->surfaces().itemSurface[num] : nullptr;
        if (!image)
        {
            temporary.reset(loadSurfaceFromFile(str));
            image = temporary.get();
            if (num < (int)gui->surfaces().itemSurface.size())
                gui->surfaces().itemSurface[num] = temporary.release();
        }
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
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->wIdx.data(), gui->wPic.data(),
        nullptr, nullptr, 0, 0, 0,
        shadow, alpha,
        (char*)gui->blockImg2.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight, sizeof(int16_t),
        depth, mixColor, mixAlpha);
}

void GuiRenderer::initialBPic(int num, int px, int py, SDL_Surface* img, int widthI, int heightI,
    char* blockW, int widthW, int heightW, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureMapTiles(MapTiles::Battle);
    if (num <= 0 || num >= gui->bPicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->wIdx.data(), gui->wPic.data(),
        nullptr, img, widthI, heightI, (int)sizeof(int16_t),
        0, 0, blockW, nullptr, widthW, heightW, 0, depth, mixColor, mixAlpha);
}

void GuiRenderer::drawEPic(int num, int px, int py)
{

    ensureEffects();
    if (num < 0 || num >= gui->ePicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->eIdx.data(), gui->ePic.data(),
        nullptr, nullptr, 0, 0, 0, 0, 0);
}

void GuiRenderer::drawEPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha)
{

    ensureEffects();
    if (num < 0 || num >= gui->ePicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->eIdx.data(), gui->ePic.data(),
        nullptr, gui->surfaces().screen, screenWidth(), screenHeight(), gui->surfaces().screen->pitch,
        shadow, alpha,
        (char*)gui->blockImg2.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight, sizeof(int16_t),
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
    if (gui->fPic[headnum].empty())
    {
        return;
    }
    if (num < 0 || num >= (int)gui->fIdx[headnum].size())
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->fIdx[headnum].data(), gui->fPic[headnum].data(),
        nullptr, gui->surfaces().screen, screenWidth(), screenHeight(), gui->surfaces().screen->pitch,
        shadow, alpha,
        (char*)gui->blockImg2.data(), (const char*)&gui->blockScreen,
        gui->imageWidth, gui->imageHeight, sizeof(int16_t),
        depth, mixColor, mixAlpha);
}

void GuiRenderer::drawCPic(int num, int px, int py, int shadow, int alpha)
{

    if (num < 0 || num >= gui->cPicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->cIdx.data(), gui->cPic.data(),
        nullptr, nullptr, 0, 0, 0, shadow, alpha);
}

void GuiRenderer::drawCPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha)
{

    if (num < 0 || num >= gui->cPicAmount)
    {
        return;
    }
    drawRle8Pic((const char*)gui->aCol, num, px, py, gui->cIdx.data(), gui->cPic.data(),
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

void GuiRenderer::redraw()
{

    switch (view.state.location)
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

void GuiRenderer::recordFreshScreen(int x, int y, int w, int h)
{

    if (!gui->surfaces().screen || !gui->surfaces().freshScreen)
    {
        return;
    }
    if (w == 0)
    {
        w = screenWidth();
    }
    if (h == 0)
    {
        h = screenHeight();
    }
    SDL_Rect r = { x, y, w, h };
    blit(gui->surfaces().screen, &r, gui->surfaces().freshScreen, &r);
}

void GuiRenderer::loadFreshScreen(int x, int y, int w, int h)
{

    if (!gui->surfaces().screen || !gui->surfaces().freshScreen)
    {
        return;
    }
    if (w == 0)
    {
        w = screenWidth();
    }
    if (h == 0)
    {
        h = screenHeight();
    }
    SDL_Rect r = { x, y, w, h };
    blit(gui->surfaces().freshScreen, &r, gui->surfaces().screen, &r);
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

void WorldMapOverview::draw(GuiRenderer& renderer) const
{
    renderer.ensureMapTiles(MapTiles::World);
    // The overview is a single raster layer. Decode each terrain color once,
    // independently of the full-size sprite's offsets and clipping.
    std::vector<uint32_t> colors(renderer.gui->mIdx.size(), 0);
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
        size_t offset = num == 0 ? 0 : renderer.gui->mIdx[num - 1];
        size_t end = std::min<size_t>(renderer.gui->mIdx[num], renderer.gui->mPic.size());
        if (offset + 8 > end)
        {
            return color;
        }
        for (size_t row = offset + 8; row < end;)
        {
            size_t length = renderer.gui->mPic[row++];
            size_t next = std::min(row + length, end);
            while (row + 2 <= next)
            {
                row++;    // transparent run
                int count = renderer.gui->mPic[row++];
                if (count > 0 && row + count <= next)
                {
                    int index = renderer.gui->mPic[row] * 3;
                    color = SDL_MapSurfaceRGB(renderer.gui->surfaces().screen, renderer.gui->aCol[index] * 4, renderer.gui->aCol[index + 1] * 4, renderer.gui->aCol[index + 2] * 4);
                    return color;
                }
            }
            row = next;
        }
        return color;
    };

    renderer.gui->presenter.clear(renderer.gui->surfaces().screen);
    for (int y = 0; y < renderer.gui->surfaces().screen->h; y++)
    {
        auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(renderer.gui->surfaces().screen->pixels) + y * renderer.gui->surfaces().screen->pitch);
        for (int x = 0; x < renderer.gui->surfaces().screen->w; x++)
        {
            auto tile = mapPosition((float)x, (float)y);
            if (tile.x >= 0 && tile.x < 480 && tile.y >= 0 && tile.y < 480)
            {
                row[x] = terrainColor(renderer.view.content.earth[tile.x][tile.y] / 2);
            }
        }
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
            int i1 = view.state.worldX + i + (sum / 2);
            int i2 = view.state.worldY - i + (sum - sum / 2);
            TPosition pos = getPositionOnScreen(i1, i2, view.state.worldX, view.state.worldY);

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
                if (i1 == view.state.worldX && i2 == view.state.worldY)
                {
                    if (view.state.inShip == 0)
                    {
                        if (animation.mainMapStill == 0)
                        {
                            num = 2501 + view.state.worldFacing * 7 + animation.mainMapStep;
                        }
                        else
                        {
                            num = 2528 + view.state.worldFacing * 6 + animation.mainMapStep;
                        }
                    }
                    else
                    {
                        num = 3715 + view.state.worldFacing * 4 + (animation.mainMapStep + 1) / 2;
                    }
                }

                if (num > 0 && num < gui->mPicAmount)
                {
                    BuildArray[k].x = i1;
                    BuildArray[k].y = i2;
                    BuildArray[k].b = num;

                    // 按Pascal版计算排序深度
                    int16_t width = *(int16_t*)(&gui->mPic[gui->mIdx[num - 1]]);
                    int16_t height = *(int16_t*)(&gui->mPic[gui->mIdx[num - 1] + 2]);
                    int16_t xoffset = *(int16_t*)(&gui->mPic[gui->mIdx[num - 1] + 4]);
                    int16_t yoffset = *(int16_t*)(&gui->mPic[gui->mIdx[num - 1] + 6]);
                    BuildArray[k].c = ((i1 + i2) - (width + 35) / 36 - (yoffset - height + 1) / 9) * 1024 + i2;
                    if (i1 == view.state.worldX && i2 == view.state.worldY)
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
        TPosition pos = getPositionOnScreen(BuildArray[i].x, BuildArray[i].y, view.state.worldX, view.state.worldY);
        drawMPic(BuildArray[i].b, pos.x, pos.y);
    }

    if (preferences.showSubsceneName != 0)
    {
        for (int snum = 0; snum < view.state.sceneAmount; snum++)
        {
            int sx = view.state.scenes[snum].MainEntranceX1;
            int sy = view.state.scenes[snum].MainEntranceY1;
            if (sx < 0 || sx >= 480 || sy < 0 || sy >= 480)
            {
                continue;
            }

            TPosition pos = getPositionOnScreen(sx, sy, view.state.worldX, view.state.worldY);
            std::string name = cp950toutf8(view.state.scenes[snum].Name, sizeof(view.state.scenes[snum].Name));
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

    drawSceneWithoutRole(view.state.sceneX, view.state.sceneY);
}

void GuiRenderer::drawSceneWithoutRole(int cx, int cy)
{

    if (!gui->surfaces().imgScene)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(cx, cy);
    loadScenePart(lt.x, lt.y);
}

void GuiRenderer::drawRoleOnScene()
{

    drawRoleOnScene(view.state.sceneX, view.state.sceneY);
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

    if (!gui->surfaces().imgScene)
    {
        return;
    }

#ifdef __EMSCRIPTEN__
    if (onlyvisible == 0)
    {
        webLoading("正在准备场景…");
    }
#endif
    SDL_LockMutex(gui->mutex);
    preferences.loadingScene = true;

    int x1 = 0, y1 = 0, w = gui->imageWidth, h = gui->imageHeight;

    if (onlyvisible == 0)
    {
        gui->presenter.fill(gui->surfaces().imgScene, nullptr, 0xFF000000);
        if (gui->surfaces().imgSceneBack)
        {
            gui->presenter.fill(gui->surfaces().imgSceneBack, nullptr, 1);
        }
        expandGroundOnImg(gui->surfaces().imgScene, gui->imageWidth, gui->imageHeight, image.tiles[0], true);
    }
    else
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
                    TPosition pos = calPosOnImage(i1, i2);
                    initialSPic(num, pos.x, pos.y, x1, y1, w, h, 1, 0, onback);
                }
            }
        }
    }

    // 按对角线顺序绘制建筑层（保证正确遮挡）
    for (int mini = 0; mini < 64; mini++)
    {
        initialSceneOnePosition(image, mini, mini, x1, y1, w, h, calBlock(mini, mini), onback);
        for (int maxi = mini + 1; maxi < 64; maxi++)
        {
            initialSceneOnePosition(image, maxi, mini, x1, y1, w, h, calBlock(maxi, mini), onback);
            initialSceneOnePosition(image, mini, maxi, x1, y1, w, h, calBlock(mini, maxi), onback);
        }
    }

    if (onlyvisible > 0 && image.scene >= 0 && x1 >= 0 && y1 >= 0)
    {
        // 遮挡值仅更新主角附近的即可
        TPosition spos = calPosOnImage(image.x, image.y);
        int bx = spos.x - 36;
        int by = spos.y - 100;
        for (int i1 = bx; i1 <= bx + 72; i1++)
        {
            if (i1 >= 0 && i1 < gui->imageWidth)
            {
                int num = i1 * gui->imageHeight + by;
                if (by >= 0 && num >= 0 && num + 200 <= (int)gui->blockImg.size())
                {
                    memcpy(&gui->blockImg[num], &gui->blockImg2[num], 200 * sizeof(int16_t));
                }
            }
        }
        // 将ImgSceneBack的可见区域拷贝到ImgScene
        if (gui->surfaces().imgSceneBack)
        {
            SDL_Rect rect = { x1, y1, w, h };
            blit(gui->surfaces().imgSceneBack, &rect, gui->surfaces().imgScene, &rect);
        }
    }

    preferences.loadingScene = false;
    SDL_UnlockMutex(gui->mutex);
}

// 匹配Pascal版: InitialSceneOnePosition(i1, i2, x1, y1, w, h, depth, temp)
void GuiRenderer::initialSceneOnePosition(int x, int y, int x1, int y1, int w, int h, int depth, int temp)
{
    initialSceneOnePosition(sceneImage(), x, y, x1, y1, w, h, depth, temp);
}

void GuiRenderer::initialSceneOnePosition(const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp)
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
        initialSPic(num, pos.x, pos.y, x1, y1, w, h, 1, depth, temp);
    }

    // 建筑层1 (偏移 SData[4])
    if (image.tiles[1][x][y] > 0)
    {
        int num = image.tiles[1][x][y] / 2;
        initialSPic(num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth, temp);
    }

    // 建筑层2 (偏移 SData[5])
    if (image.tiles[2][x][y] > 0)
    {
        int num = image.tiles[2][x][y] / 2;
        initialSPic(num, pos.x, pos.y - image.tiles[5][x][y], x1, y1, w, h, 1, depth, temp);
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
                initialSPic(num, pos.x, pos.y - image.tiles[4][x][y], x1, y1, w, h, 1, depth, temp);
            }
        }
    }
}

int calBlock(int x, int y)
{
    return 128 * (x + y) + y;
}

void GuiRenderer::expandGroundOnImg(SDL_Surface* img, int imgW, int imgH)
{
    if (view.state.location == 1 && view.state.currentScene >= 0)
        expandGroundOnImg(img, imgW, imgH, view.state.sceneTiles[view.state.currentScene][0], true);
    else if (view.state.location == 2)
        expandGroundOnImg(img, imgW, imgH, view.state.battleField[0], false);
}

void GuiRenderer::expandGroundOnImg(SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode)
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
                initialSPic(num, pos.x, pos.y, img, imgW, imgH, nullptr, 0, 0, 0);
            }
            else if (!sceneMode)
            {
                initialBPic(num, pos.x, pos.y, img, imgW, imgH, nullptr, 0, 0, 0);
            }
        }
    }
}

void GuiRenderer::loadScenePart(int x1, int y1)
{

    if (!gui->surfaces().imgScene || !gui->surfaces().screen)
    {
        return;
    }
    gui->blockScreen.x = x1;
    gui->blockScreen.y = y1;
    SDL_Rect src = { x1, y1, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    gui->presenter.clear(gui->surfaces().screen);
    blit(gui->surfaces().imgScene, &src, gui->surfaces().screen, &dst);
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
            if (view.state.battleField[2][i1][i2] >= 0 && view.state.battleRoles[view.state.battleField[2][i1][i2]].Dead == 0)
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

    if (!gui->surfaces().imgBField)
    {
        return;
    }
    loadBfieldPart(view.state.battleCursorX, view.state.battleCursorY);
}

// 严格按Pascal版: 按地图坐标(x,y)绘制角色, 包含depth遮挡
void GuiRenderer::drawRoleOnBfield(int x, int y, uint32_t mixColor, int mixAlpha, int alpha_)
{
    if (view.state.battleField[2][x][y] < 0) return;
    const auto actor = view.state.battleRoles[view.state.battleField[2][x][y]];
    drawBattleActorImage({actor, view.state.roles[actor.rnum]}, x, y, view.state.battleCursorX, view.state.battleCursorY,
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
    std::memcpy(map.tiles, view.state.battleField, sizeof(map.tiles));
    initialBFieldImage(map);
}

void GuiRenderer::initialBFieldImage(const BattleMapImage& map)
{

    if (!gui->surfaces().imgBField)
    {
        return;
    }
    gui->presenter.fill(gui->surfaces().imgBField, nullptr, 0);
    if (gui->surfaces().imgBBuild)
    {
        gui->presenter.fill(gui->surfaces().imgBBuild, nullptr, SDL_MapSurfaceRGBA(gui->surfaces().imgBBuild, 0, 0, 0, 1));
    }
    if (!gui->blockImg2.empty())
    {
        // Pascal: FillChar($FF) → 每个 int16_t = -1, 表示"无建筑"(最小深度)
        memset(gui->blockImg2.data(), 0xFF, gui->blockImg2.size() * sizeof(int16_t));
    }
    expandGroundOnImg(gui->surfaces().imgBField, gui->imageWidth, gui->imageHeight, map.tiles[0], false);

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
        initialBPic(groundPic, pos.x, pos.y, gui->surfaces().imgBField, gui->imageWidth, gui->imageHeight, nullptr, 0, 0, 0);
    }

    int buildPic = map.tiles[1][x][y] / 2;
    if (buildPic > 0)
    {
        // Pascal: depth = CalBlock(i1, i2), 与DrawRoleOnBfield中角色depth同一尺度
        int depth = calBlock(x, y);
        // Pascal: buildings go to ImgBBuild (needBlock=1)
        initialBPic(buildPic, pos.x, pos.y, gui->surfaces().imgBBuild, gui->imageWidth, gui->imageHeight,
            (char*)gui->blockImg2.data(), gui->imageWidth, gui->imageHeight, depth);
    }
}

void GuiRenderer::loadBfieldPart(int cx, int cy, int noBuild)
{

    if (!gui->surfaces().imgBField || !gui->surfaces().screen)
    {
        return;
    }
    TPosition lt = calLtPosOnImageByCenter(cx, cy);
    gui->blockScreen.x = lt.x;
    gui->blockScreen.y = lt.y;
    SDL_Rect src = { lt.x, lt.y, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    gui->presenter.clear(gui->surfaces().screen);
    blit(gui->surfaces().imgBField, &src, gui->surfaces().screen, &dst);
    if (noBuild == 0)
    {
        loadBFieldPart2(lt.x, lt.y, 0);
    }
}

void GuiRenderer::loadBFieldPart2(int x, int y, int alpha)
{

    if (!gui->surfaces().imgBBuild || !gui->surfaces().screen)
    {
        return;
    }
    SDL_Rect src = { x, y, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
    SDL_SetSurfaceAlphaMod(gui->surfaces().imgBBuild, 255 - alpha * 255 / 100);
    blit(gui->surfaces().imgBBuild, &src, gui->surfaces().screen, &dst);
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
    if (gui->surfaces().imgBField && gui->surfaces().screen)
    {
        gui->blockScreen.x = x;
        gui->blockScreen.y = y;
        SDL_Rect src = { x, y, preferences.centerX * 2, preferences.centerY * 2 };
        SDL_Rect dst = { 0, 0, preferences.centerX * 2, preferences.centerY * 2 };
        gui->presenter.clear(gui->surfaces().screen);
        blit(gui->surfaces().imgBField, &src, gui->surfaces().screen, &dst);
    }
    // Dim the entire screen
    transBlackScreen();
    // Draw ground tiles: BField[4]>0 gets shadow=1 (highlight), BField[3]>=0 in step range gets shadow=0
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (view.state.battleField[0][i1][i2] > 0)
            {
                TPosition pos = getPositionOnScreen(i1, i2, request.originX, request.originY);
                if (effect.cells[i1][i2] > 0)
                {
                    drawBPic(view.state.battleField[0][i1][i2] / 2, pos.x, pos.y, 1);
                }
                else if (request.selection.distance[i1][i2] >= 0 && abs(i1 - request.originX) + abs(i2 - request.originY) <= step)
                {
                    drawBPic(view.state.battleField[0][i1][i2] / 2, pos.x, pos.y, 0);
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
            int bnum2 = view.state.battleField[2][i1][i2];
            if (bnum2 >= 0 && view.state.battleRoles[bnum2].Dead == 0)
            {
                uint32_t mixcolor = 0;
                int mixalpha = 0;
                if (view.state.battleRoles[bnum2].Team != view.state.battleRoles[request.actor].Team && effect.cells[i1][i2] > 0)
                {
                    mixcolor = 0xFFFFFFFF;
                    mixalpha = 20;
                }
                TPosition pos = getPositionOnScreen(i1, i2, request.originX, request.originY);
                int depth = calBlock(i1, i2);
                int rnum = view.state.battleRoles[bnum2].rnum;
                int headnum = view.state.roles[rnum].HeadNum;
                if (preferences.wmp4Pic != 0)
                {
                    drawBPic(headnum * 4 + view.state.battleRoles[bnum2].Face + view.content.beginBattleRolePic,
                        pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                else
                {
                    int num = 0;
                    for (int i = 0; i < 5; i++)
                    {
                        if (view.state.roles[rnum].AmiFrameNum[i] > 0)
                        {
                            num = view.state.battleRoles[bnum2].Face * view.state.roles[rnum].AmiFrameNum[i];
                            break;
                        }
                    }
                    drawFPic(headnum, num, pos.x, pos.y, 0, 75, depth, mixcolor, mixalpha);
                }
                if (preferences.showBattleHp != 0)
                {
                    // HP bar above head
                    int maxHP = view.state.roles[rnum].MaxHP;
                    int curHP = view.state.roles[rnum].CurrentHP;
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
                            uint32_t bc = (view.state.battleRoles[bnum2].Team == 0) ? colColor(0x30) : colColor(0x14);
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
            int x = gui->cloud[i].Positionx - (-view.state.worldX * 18 + view.state.worldY * 18 + 8640 - preferences.centerX);
            int y = gui->cloud[i].Positiony - (view.state.worldX * 9 + view.state.worldY * 9 + 9 - preferences.centerY);
            drawCPic(gui->cloud[i].Picnum, x, y, gui->cloud[i].Shadow, gui->cloud[i].Alpha,
                gui->cloud[i].mixColor, gui->cloud[i].mixAlpha);
        }
    }
}

void GuiRenderer::drawProgress()
{
    drawProgress({view.state.battleRoles, static_cast<size_t>(view.state.battleRoleCount)});
}

void GuiRenderer::drawProgress(std::span<const TBattleRole> actors)
{
    drawProgress(actors, view.state.semiRealTime == 1);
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
    // The legacy virtual-key renderer is disabled.
}

} // namespace kysppc
