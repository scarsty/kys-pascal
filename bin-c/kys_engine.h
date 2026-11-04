#pragma once
#include "kys_content_io.h"
#include "kys_text.h"

struct GameRuntime;
// kys_engine.h - 基础引擎：音频、文件IO、绘图、文字、屏幕管理
// 对应 kys_engine.pas

#include "kys_type.h"
#include <string>

// 音频
void InitialMusic(GameRuntime& game);
void ApplyAudioVolume(GameRuntime& game);
void PlayMP3(GameRuntime& game, int MusicNum, int times, int frombeginning = 1);
void PlayMP3(GameRuntime& game, const char* filename, int times);
void StopMP3(GameRuntime& game, int frombeginning = 1);
void PlaySound(GameRuntime& game, int SoundNum, int times);
void PlaySound(GameRuntime& game, int SoundNum);
void PlaySound(GameRuntime& game, int SoundNum, int times, int x, int y, int z);
void PlaySoundA(GameRuntime& game, int SoundNum, int times);

// 文件读取
void ReadTiles(GameRuntime& game);
enum class MapTiles
{
    World,
    Scene,
    Battle
};
void EnsureMapTiles(GameRuntime& game, MapTiles tiles);
void EnsurePortraits(GameRuntime& game);
void EnsureEffects(GameRuntime& game);
void InitialFonts(GameRuntime& game);
void FreeFileBuffer(char*& p);

SDL_Surface* LoadSurfaceFromFile(const std::string& filename);
SDL_Surface* LoadSurfaceFromMem(const char* p, int len);
void FreeAllSurface();

// 基本绘图
uint32_t GetPixel(SDL_Surface* surface, int x, int y);
void PutPixel(GameRuntime& game, SDL_Surface* surface, int x, int y, uint32_t pixel);
void display_img(GameRuntime& game, const char* file_name, int x, int y);
uint32_t ColColor(GameRuntime& game, uint8_t num);
void DrawRectangle(GameRuntime& game, SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha);
void DrawRectangleWithoutFrame(GameRuntime& game, SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha);

// RLE8绘图
bool JudgeInScreen(int px, int py, int w, int h, int xs, int ys);
bool JudgeInScreen(int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh);
void DrawRLE8Pic(GameRuntime& game, const char* colorPanel, int num, int px, int py,
    const int* Pidx, const uint8_t* Ppic,
    const char* RectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow);
void DrawRLE8Pic(GameRuntime& game, const char* colorPanel, int num, int px, int py,
    const int* Pidx, const uint8_t* Ppic,
    const char* RectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha);
void DrawRLE8Pic(GameRuntime& game, const char* colorPanel, int num, int px, int py,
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
void DrawText(GameRuntime& game, const std::string& word, int x_pos, int y_pos, uint32_t color);
void DrawEngText(GameRuntime& game, const std::string& word, int x_pos, int y_pos, uint32_t color);
void DrawShadowText(GameRuntime& game, const std::string& word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawEngShadowText(GameRuntime& game, const std::string& word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawBig5Text(GameRuntime& game, const char* str, int x_pos, int y_pos, uint32_t color);
void DrawBig5ShadowText(GameRuntime& game, const char* word, int x_pos, int y_pos, uint32_t color1, uint32_t color2);
void DrawTextWithRect(GameRuntime& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
void DrawTextWithRectNoUpdate(GameRuntime& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);

// 系统
void ChangeCol(GameRuntime& game);
void UpdateScreen(GameRuntime& game, SDL_Surface* scr1, int x, int y, int w, int h);
void SDL_GetMouseState2(int& x, int& y);
void ResizeWindow(int w, int h);
void SwitchFullscreen(GameRuntime& game);
void QuitConfirm(GameRuntime& game);
uint32_t CheckBasicEvent(GameRuntime& game);
int AngleToDirection(double y, double x);
void UpdateAllScreen(GameRuntime& game);
void ApplyRenderScale();
void TransBlackScreen(GameRuntime& game);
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
