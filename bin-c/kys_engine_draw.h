#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TPosition;
struct TBuildInfo;
// 基本绘图
uint32_t getPixel(SDL_Surface* surface, int x, int y);
void putPixel(GuiContext& game, SDL_Surface* surface, int x, int y, uint32_t pixel);
void displayImage(GuiContext& game, const char* fileName, int x, int y);
uint32_t colColor(GuiContext& game, uint8_t num);
void drawRectangle(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha);
void drawRectangleWithoutFrame(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha);

// RLE8绘图
bool judgeInScreen(GuiResources& gui, int px, int py, int w, int h, int xs, int ys);
bool judgeInScreen(GuiResources& gui, int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh);
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow);
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha);
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha,
    char* blockImageW, const char* blockPosition,
    int widthW, int heightW, int sizeW,
    int depth, uint32_t mixColor, int mixAlpha,
    int totalpix = 0);
TPosition getPositionOnScreen(GuiResources& gui, int x, int y, int centerX, int centerY);


} // namespace kysppc
