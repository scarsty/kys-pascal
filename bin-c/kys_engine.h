#pragma once
#include "kys_content_io.h"
#include "kys_text.h"

// kys_engine.h - 基础引擎：音频、文件IO、绘图、文字、屏幕管理
// 对应 kys_engine.pas

#include "kys_gui_context.h"
#include <string>

namespace kysppc
{
class GuiResources;
struct GuiContext;

// 音频
void initialMusic(GuiContext& game);
void applyAudioVolume(GuiContext& game);
void playMp3(GuiContext& game, int musicNum, int times, int fromBeginning = 1);
void playMp3(GuiContext& game, const char* filename, int times);
void stopMp3(GuiContext& game, int fromBeginning = 1);
void playSound(GuiContext& game, int soundNum, int times);
void playSound(GuiContext& game, int soundNum);
void playSound(GuiContext& game, int soundNum, int times, int x, int y, int z);
void playSoundA(GuiContext& game, int soundNum, int times);

// 文件读取
void readTiles(GuiContext& game);
enum class MapTiles
{
    World,
    Scene,
    Battle
};
void ensureMapTiles(GuiContext& game, MapTiles tiles);
void ensurePortraits(GuiContext& game);
void ensureEffects(GuiContext& game);
void initialFonts(GuiContext& game);
void freeFileBuffer(char*& p);

SDL_Surface* loadSurfaceFromFile(const std::string& filename);
SDL_Surface* loadSurfaceFromMem(const char* p, int len);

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

// 文字
void drawText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color);
void drawEngText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color);
void drawShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawEngShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawBig5Text(GuiContext& game, const char* str, int xPos, int yPos, uint32_t color);
void drawBig5ShadowText(GuiContext& game, const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawTextWithRect(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
void drawTextWithRectNoUpdate(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);

// 系统
void changeCol(GuiContext& game);
void updateScreen(GuiContext& game, SDL_Surface* scr1, int x, int y, int w, int h);
void getMouseState(GuiResources& gui, int& x, int& y);
void resizeWindow(GuiResources& gui, int w, int h);
void switchFullscreen(GuiContext& game);
void quitConfirm(GuiContext& game);
uint32_t checkBasicEvent(GuiContext& game);
int angleToDirection(GuiResources& gui, double y, double x);
void updateAllScreen(GuiContext& game);
void applyRenderScale(GuiResources& gui);
void transBlackScreen(GuiContext& game);
void cleanKeyValue(GuiResources& gui);
bool inReturn(GuiResources& gui, int x, int y);
bool inEscape(GuiResources& gui, int x, int y);
uint32_t inVirtualKey(GuiResources& gui, int x, int y, uint32_t& value);
void getMousePosition(GuiResources& gui, int& x, int& y, int x0, int y0, int yp = 0);
void getMapPositionFromScreen(GuiResources& gui, int& x, int& y, float px, float py, int x0, int y0, int yp = 0);
bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h);
bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h, int& x1, int& y1);
int regionParameter(int x, int x1, int x2);
void quickSortB(TBuildInfo* a, int l, int r);

// 文字辅助
int drawLength(const std::string& str);
int drawLength(const char* p);
int utf8follow(char c1);
void swap(uint32_t& x, uint32_t& y);

// 简繁转换

// 调试
void tic(GuiResources& gui);
void toc(GuiResources& gui);
void kyslog(const char* fmt, ...);

bool inRegion(int x1, int y1, int x, int y, int w, int h);

bool eventFilter(void* p, SDL_Event* e);

} // namespace kysppc
