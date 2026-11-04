#pragma once
#include "kys_content_io.h"
#include "kys_text.h"

struct GuiContext;
// kys_engine.h - 基础引擎：音频、文件IO、绘图、文字、屏幕管理
// 对应 kys_engine.pas

#include "kys_type.h"
#include <string>

// 音频
void InitialMusic(GuiContext& game);
void ApplyAudioVolume(GuiContext& game);
void PlayMP3(GuiContext& game, int MusicNum, int times, int frombeginning = 1);
void PlayMP3(GuiContext& game, const char* filename, int times);
void StopMP3(GuiContext& game, int frombeginning = 1);
void PlaySound(GuiContext& game, int SoundNum, int times);
void PlaySound(GuiContext& game, int SoundNum);
void PlaySound(GuiContext& game, int SoundNum, int times, int x, int y, int z);
void PlaySoundA(GuiContext& game, int SoundNum, int times);

// 文件读取
void ReadTiles(GuiContext& game);
enum class MapTiles
{
    World,
    Scene,
    Battle
};
void EnsureMapTiles(GuiContext& game, MapTiles tiles);
void EnsurePortraits(GuiContext& game);
void EnsureEffects(GuiContext& game);
void InitialFonts(GuiContext& game);
void FreeFileBuffer(char*& p);

SDL_Surface* LoadSurfaceFromFile(const std::string& filename);
SDL_Surface* LoadSurfaceFromMem(const char* p, int len);
void FreeAllSurface();

// 基本绘图
uint32_t GetPixel(SDL_Surface* surface, int x, int y);
void PutPixel(GuiContext& game, SDL_Surface* surface, int x, int y, uint32_t pixel);
void display_img(GuiContext& game, const char* file_name, int x, int y);
uint32_t ColColor(GuiContext& game, uint8_t num);
void DrawRectangle(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha);
void DrawRectangleWithoutFrame(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha);

// RLE8绘图
bool JudgeInScreen(int px, int py, int w, int h, int xs, int ys);
bool JudgeInScreen(int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh);
void DrawRLE8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* Pidx, const uint8_t* Ppic,
    const char* RectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow);
void DrawRLE8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* Pidx, const uint8_t* Ppic,
    const char* RectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha);
void DrawRLE8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* Pidx, const uint8_t* Ppic,
    const char* RectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha,
    char* BlockImageW, const char* BlockPosition,
    int widthW, int heightW, int sizeW,
    int depth, uint32_t mixColor, int mixAlpha,
    int totalpix = 0);
TPosition GetPositionOnScreen(int x, int y, int CenterX, int CenterY);

// 文字
void DrawText(GuiContext& game, const std::string& word, int x_pos, int y_pos, uint32_t color);
void DrawEngText(GuiContext& game, const std::string& word, int x_pos, int y_pos, uint32_t color);
void DrawShadowText(GuiContext& game, const std::string& word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawEngShadowText(GuiContext& game, const std::string& word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawBig5Text(GuiContext& game, const char* str, int x_pos, int y_pos, uint32_t color);
void DrawBig5ShadowText(GuiContext& game, const char* word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawTextWithRect(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
void DrawTextWithRectNoUpdate(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);

// 系统
void ChangeCol(GuiContext& game);
void UpdateScreen(GuiContext& game, SDL_Surface* scr1, int x, int y, int w, int h);
void SDL_GetMouseState2(int& x, int& y);
void ResizeWindow(int w, int h);
void SwitchFullscreen(GuiContext& game);
void QuitConfirm(GuiContext& game);
uint32_t CheckBasicEvent(GuiContext& game);
int AngleToDirection(double y, double x);
void UpdateAllScreen(GuiContext& game);
void ApplyRenderScale();
void TransBlackScreen(GuiContext& game);
void CleanKeyValue();
bool inReturn(int x, int y);
bool inEscape(int x, int y);
uint32_t inVirtualKey(int x, int y, uint32_t& value);
void GetMousePosition(int& x, int& y, int x0, int y0, int yp = 0);
void GetMapPositionFromScreen(int& x, int& y, float px, float py, int x0, int y0, int yp = 0);
bool MouseInRegion(int x, int y, int w, int h);
bool MouseInRegion(int x, int y, int w, int h, int& x1, int& y1);
int RegionParameter(int x, int x1, int x2);
void QuickSortB(TBuildInfo* a, int l, int r);

// 文字辅助
int DrawLength(const std::string& str);
int DrawLength(const char* p);
int utf8follow(char c1);
void swap(uint32_t& x, uint32_t& y);

// 简繁转换

// 调试
void tic();
void toc();
void kyslog(const char* fmt, ...);

bool InRegion(int x1, int y1, int x, int y, int w, int h);

bool EventFilter(void* p, SDL_Event* e);
