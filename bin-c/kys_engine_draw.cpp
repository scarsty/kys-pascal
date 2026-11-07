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

static uint8_t blendByteByPercent(uint8_t a, uint8_t b, int percent)
{
    return (uint8_t)((a * (100 - percent) + b * percent) / 100);
}

static uint32_t blendRgbaByPercent(uint32_t src, uint32_t dst, int percent)
{
    uint8_t sr = (src >> 16) & 0xFF, sg = (src >> 8) & 0xFF, sb = src & 0xFF;
    uint8_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    return (blendByteByPercent(sr, dr, percent) << 16) | (blendByteByPercent(sg, dg, percent) << 8) | blendByteByPercent(sb, db, percent);
}

// ---- 基本绘图 ----

uint32_t getPixel(SDL_Surface* surface, int x, int y)
{
    if (!surface)
    {
        return 0;
    }
    if (x < 0 || y < 0 || x >= surface->w || y >= surface->h)
    {
        return 0;
    }
    uint32_t* pixels = (uint32_t*)surface->pixels;
    return pixels[y * (surface->pitch / 4) + x];
}

void GuiRenderer::putPixel(SDL_Surface* surface, int x, int y, uint32_t pixel)
{
    auto& game = *this;

    if (!surface)
    {
        return;
    }
    if (x < 0 || y < 0 || x >= surface->w || y >= surface->h)
    {
        return;
    }
    uint32_t* pixels = (uint32_t*)surface->pixels;
    game.gui->presenter.pixel(surface, x, y, pixel);
    pixels[y * (surface->pitch / 4) + x] = pixel;
}

void GuiRenderer::displayImage(const char* fileName, int x, int y)
{
    auto& game = *this;

    std::string name(fileName);
    SDL_Surface* img = nullptr;
    if (name == game.gui->surfaces().cachedImageName && game.gui->surfaces().cachedImage)
    {
        img = game.gui->surfaces().cachedImage;
    }
    else
    {
        std::string fullpath = checkFileName(game.view, name);
        img = loadSurfaceFromFile(fullpath);
        game.gui->surfaces().cachedImage = img;
        game.gui->surfaces().cachedImageName = name;
    }
    if (!img)
    {
        return;
    }
    if (x < 0)
    {
        x = game.gui->centerX - img->w / 2;
    }
    if (y < 0)
    {
        y = game.gui->centerY - img->h / 2;
    }
    SDL_Rect dst = { x, y, img->w, img->h };
    game.gui->presenter.blit(img, nullptr, game.gui->surfaces().screen, &dst);
}

uint32_t GuiRenderer::colColor(uint8_t num)
{
    auto& game = *this;

    if (num * 3 + 2 >= 768)
    {
        return 0;
    }
    return SDL_MapRGB(SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format),
        SDL_GetSurfacePalette(game.gui->surfaces().screen),
        game.gui->aCol[num * 3] * 4, game.gui->aCol[num * 3 + 1] * 4, game.gui->aCol[num * 3 + 2] * 4);
}

void GuiRenderer::drawRectangle(SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha)
{
    auto& game = *this;

    if (!sur)
    {
        return;
    }
    SurfacePtr tempscrOwner(SDL_CreateSurface(w + 1, h + 1,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask)), SurfaceDeleter{&game.gui->presenter});
    SDL_Surface* tempscr = tempscrOwner.get();
    if (!tempscr)
    {
        return;
    }

    uint8_t r, g, b, r1, g1, b1;
    SDL_GetRGB(colorin, SDL_GetPixelFormatDetails(tempscr->format),
        SDL_GetSurfacePalette(tempscr), &r, &g, &b);
    SDL_GetRGB(colorframe, SDL_GetPixelFormatDetails(tempscr->format),
        SDL_GetSurfacePalette(tempscr), &r1, &g1, &b1);

    game.gui->presenter.fill(tempscr, nullptr,
        SDL_MapSurfaceRGBA(tempscr, r, g, b, (uint8_t)(alpha * 255 / 100)));

    for (int i1 = 0; i1 <= w; i1++)
    {
        for (int i2 = 0; i2 <= h; i2++)
        {
            int l1 = i1 + i2;
            int l2 = -(i1 - w) + i2;
            int l3 = i1 - (i2 - h);
            int l4 = -(i1 - w) - (i2 - h);
            // 4角裁切
            if (!((l1 >= 4) && (l2 >= 4) && (l3 >= 4) && (l4 >= 4)))
            {
                putPixel(tempscr, i1, i2, 0);
            }
            // 框线 + 渐变alpha
            if (((l1 >= 4) && (l2 >= 4) && (l3 >= 4) && (l4 >= 4) && ((i1 == 0) || (i1 == w) || (i2 == 0) || (i2 == h))) || ((l1 == 4) || (l2 == 4) || (l3 == 4) || (l4 == 4)))
            {
                double frac = (double)i1 / w + (double)i2 / h - 1.0;
                uint8_t a = (uint8_t)(int)(250.0 - fabs(frac) * 150.0);
                putPixel(tempscr, i1, i2,
                    SDL_MapSurfaceRGBA(tempscr, r1, g1, b1, a));
            }
        }
    }

    SDL_Rect dst = { x, y, 0, 0 };
    game.gui->presenter.blit(tempscr, nullptr, sur, &dst);
}

void GuiRenderer::drawRectangleWithoutFrame(SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha)
{
    auto& game = *this;

    if (!sur)
    {
        return;
    }
    SurfacePtr tempOwner(SDL_CreateSurface(w, h,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask)), SurfaceDeleter{&game.gui->presenter});
    SDL_Surface* temp = tempOwner.get();
    if (!temp)
    {
        return;
    }
    game.gui->presenter.fill(temp, nullptr, colorin | 0xFF000000);
    SDL_SetSurfaceAlphaMod(temp, (uint8_t)(alpha * 255 / 100));
    SDL_Rect dst = { x, y, 0, 0 };
    game.gui->presenter.blit(temp, nullptr, sur, &dst);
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

// 基础RLE8解码绘制 (shadow only)
void GuiRenderer::drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow)
{
    auto& game = *this;

    drawRle8Pic(colorPanel, num, px, py, pictureOffsets, pictureBytes, rectArea, Image,
        widthI, heightI, sizeI, shadow, 0);
}

// RLE8解码绘制 with alpha
void GuiRenderer::drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha)
{
    auto& game = *this;

    drawRle8Pic(colorPanel, num, px, py, pictureOffsets, pictureBytes, rectArea, Image,
        widthI, heightI, sizeI, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, 0, 0, 0, 0);
}

// 完整RLE8解码绘制 - 严格按照Pascal版逻辑实现
// colorPanel: 调色板指针 (每色3字节)
// num, px, py: 图片编号和绘制位置
// Pidx, Ppic: 图片索引和数据
// RectArea: 绘制范围矩形(4个int), nullptr表示全屏
// Image: 目标表面, nullptr则画到screen
// widthI, heightI, sizeI: 映像尺寸和单位大小
// shadow: 亮度调整(加到乘数4上)
// alpha: 透明度(低8位为未遮挡alpha, 高8位为被遮挡alpha)
// BlockImageW: 深度映像, 写入depth用于遮挡
// BlockPosition: 遮挡偏移(2个int: blockx, blocky)
// widthW, heightW, sizeW: BlockImageW尺寸
// depth: 绘图优先级/深度
// mixColor, mixAlpha: 混合颜色和混合度
// totalpix: 最大绘制像素数, 0表示不限制
void GuiRenderer::drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha,
    char* blockImageW, const char* blockPosition,
    int widthW, int heightW, int sizeW,
    int depth, uint32_t mixColor, int mixAlpha, int totalpix)
{
    auto& game = *this;

    if (!pictureOffsets || !pictureBytes)
    {
        return;
    }
    if (num < 0)
    {
        return;
    }

    // 计算数据偏移
    int offset = 0;
    if (num != 0)
    {
        offset = pictureOffsets[num - 1];
    }

    const uint8_t* data = pictureBytes + offset;

    // RLE8头部: w(2), h(2), xs(2), ys(2)
    int16_t w = *(const int16_t*)(data);
    int16_t h = *(const int16_t*)(data + 2);
    int16_t xs = *(const int16_t*)(data + 4);
    int16_t ys = *(const int16_t*)(data + 6);
    data += 8;

    int pixdepth = 0;
    int curdepth = 0;
    int total = 0;

    if (Image == nullptr)
    {
        Image = game.gui->surfaces().screen;
    }
    if (!Image)
    {
        return;
    }

    // 确定绘制区域
    SDL_Rect area;
    if (rectArea != nullptr)
    {
        area = *(const SDL_Rect*)rectArea;
    }
    else
    {
        area.x = 0;
        area.y = 0;
        area.w = Image->w;
        area.h = Image->h;
    }

    // 读取遮挡偏移
    int blockx = 0, blocky = 0;
    if (blockPosition != nullptr)
    {
        blockx = *(const int*)(blockPosition);
        blocky = *(const int*)(blockPosition + 4);
    }

    // 预解析混合色
    bool hasMixColor = (Image == game.gui->surfaces().screen) && (mixAlpha != 0);
    uint8_t mixColor1 = 0, mixColor2 = 0, mixColor3 = 0, mixColor4 = 0;
    if (hasMixColor)
    {
        SDL_GetRGBA(mixColor, SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format),
            SDL_GetSurfacePalette(game.gui->surfaces().screen),
            &mixColor1, &mixColor2, &mixColor3, &mixColor4);
    }

    int alpha1 = (alpha >> 8) & 0xFF;

    // 边界检查
    if ((w <= 1 && h <= 1) || (px - xs + w < area.x) || (px - xs >= area.x + area.w) || (py - ys + h < area.y) || (py - ys >= area.y + area.h))
    {
        return;
    }

    const uint8_t* colPanel = (const uint8_t*)colorPanel;

    // 逐行解码
    for (int iy = 1; iy <= h; iy++)
    {
        int l = *data;    // 本行entry数量 (1字节)
        data++;
        int ww = 1;    // 当前列位置, 从1开始
        int p = 0;     // 状态: 0=读跳过, 1=读像素数, >=2=逐像素绘制

        for (int ix = 1; ix <= l; ix++)
        {
            int l1 = *data;
            data++;

            if (p == 0)
            {
                // 跳过l1个空白像素
                ww = ww + l1;
                p = 1;
            }
            else if (p == 1)
            {
                // 接下来有l1个像素数据
                p = 2 + l1;
            }
            else if (p > 2)
            {
                p = p - 1;
                // l1是颜色索引, 绘制像素
                int x = ww - xs + px;
                int y = iy - ys + py;
                if (x >= area.x && y >= area.y && x < area.x + area.w && y < area.y + area.h)
                {
                    uint8_t pix1 = colPanel[l1 * 3] * (4 + shadow);
                    uint8_t pix2 = colPanel[l1 * 3 + 1] * (4 + shadow);
                    uint8_t pix3 = colPanel[l1 * 3 + 2] * (4 + shadow);
                    uint8_t pix4 = 0;

                    if (Image == game.gui->surfaces().screen)
                    {
                        // 画到屏幕
                        if (hasMixColor)
                        {
                            // BlendRGBAByPercent: r = BlendByte(srcR, r, percent)
                            pix1 = (uint8_t)((mixAlpha * mixColor1 + (100 - mixAlpha) * pix1) / 100);
                            pix2 = (uint8_t)((mixAlpha * mixColor2 + (100 - mixAlpha) * pix2) / 100);
                            pix3 = (uint8_t)((mixAlpha * mixColor3 + (100 - mixAlpha) * pix3) / 100);
                            pix4 = (uint8_t)((mixAlpha * mixColor4 + (100 - mixAlpha) * pix4) / 100);
                        }

                        int isAlpha = 0;
                        if (alpha != 0)
                        {
                            if (blockImageW == nullptr)
                            {
                                isAlpha = 1;
                            }
                            else
                            {
                                // 需要遮挡判断
                                int bx = x + blockx;
                                int by = y + blocky;
                                if (bx >= 0 && bx < widthW && by >= 0 && by < heightW)
                                {
                                    pixdepth = *(const int16_t*)(blockImageW + (bx * heightW + by) * sizeW);
                                    curdepth = depth;
                                    if (pixdepth >= curdepth)
                                    {
                                        isAlpha = 1;
                                    }
                                    else
                                    {
                                        isAlpha = 0;
                                    }
                                }
                            }

                            if (isAlpha == 1 && alpha < 100)
                            {
                                uint32_t colorin = getPixel(game.gui->surfaces().screen, x, y);
                                uint8_t color1, color2, color3, color4;
                                SDL_GetRGBA(colorin, SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format),
                                    SDL_GetSurfacePalette(game.gui->surfaces().screen),
                                    &color1, &color2, &color3, &color4);
                                // BlendRGBAByPercent(pix, color, alpha)
                                int a = alpha;
                                pix1 = (uint8_t)((a * color1 + (100 - a) * pix1) / 100);
                                pix2 = (uint8_t)((a * color2 + (100 - a) * pix2) / 100);
                                pix3 = (uint8_t)((a * color3 + (100 - a) * pix3) / 100);
                                pix4 = (uint8_t)((a * color4 + (100 - a) * pix4) / 100);
                            }

                            if (isAlpha == 0 && alpha1 > 0 && alpha1 <= 100)
                            {
                                uint32_t colorin = getPixel(game.gui->surfaces().screen, x, y);
                                uint8_t color1, color2, color3, color4;
                                SDL_GetRGBA(colorin, SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format),
                                    SDL_GetSurfacePalette(game.gui->surfaces().screen),
                                    &color1, &color2, &color3, &color4);
                                pix1 = (uint8_t)((alpha1 * color1 + (100 - alpha1) * pix1) / 100);
                                pix2 = (uint8_t)((alpha1 * color2 + (100 - alpha1) * pix2) / 100);
                                pix3 = (uint8_t)((alpha1 * color3 + (100 - alpha1) * pix3) / 100);
                                pix4 = (uint8_t)((alpha1 * color4 + (100 - alpha1) * pix4) / 100);
                            }
                        }

                        uint32_t pix = SDL_MapSurfaceRGBA(game.gui->surfaces().screen, pix1, pix2, pix3, 255);
                        if (alpha < 100 || pixdepth <= curdepth)
                        {
                            putPixel(game.gui->surfaces().screen, x, y, pix);
                            total++;
                            if (totalpix > 0 && total >= totalpix)
                            {
                                return;
                            }
                        }
                    }
                    else
                    {
                        // 画到映像Image
                        if (x < widthI && y < heightI)
                        {
                            if (blockImageW != nullptr)
                            {
                                *(int16_t*)(blockImageW + (x * heightI + y) * sizeI) = (int16_t)depth;
                            }
                            uint32_t pix = SDL_MapSurfaceRGBA(game.gui->surfaces().screen, pix1, pix2, pix3, 255);
                            putPixel(Image, x, y, pix);
                            total++;
                            if (totalpix > 0 && total >= totalpix)
                            {
                                return;
                            }
                        }
                    }
                }
                ww = ww + 1;
                if (p == 2)
                {
                    p = 0;
                }
            }
        }
    }
}

TPosition GuiRenderer::getPositionOnScreen(int x, int y, int centerX, int centerY)
{
    auto& gui = *this->gui;
    TPosition p;
    p.x = -(x - centerX) * 18 + (y - centerY) * 18 + gui.centerX;
    p.y = (x - centerX) * 9 + (y - centerY) * 9 + gui.centerY;
    return p;
}


} // namespace kysppc
