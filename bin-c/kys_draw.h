#pragma once

struct GuiContext;
struct SceneImage;
struct BattleMapImage;
// kys_draw.h - 高层绘图：贴图、场景、战场
// 对应 kys_draw.pas

#include "kys_type.h"
#include <string>
#include <span>

// 各类贴图绘制
void DrawTitlePic(GuiContext& game, int num, int px, int py);
void DrawMPic(GuiContext& game, int num, int px, int py);
void DrawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix);
void DrawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh);
void DrawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha);
void DrawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawSPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void InitialSPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void InitialSPic(GuiContext& game, int num, int px, int py, int areaX, int areaY, int areaW, int areaH, int needBlock = 0, int depth = 0, int temp = 0);
void DrawHeadPic(GuiContext& game, int num, int px, int py);
void DrawHeadPic(GuiContext& game, int num, int px, int py, SDL_Surface* scr);
void DrawHeadPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawIPic(GuiContext& game, int num, int px, int py);
void DrawIPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawBPic(GuiContext& game, int num, int px, int py, int shadow);
void DrawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha);
void DrawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void InitialBPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void DrawEPic(GuiContext& game, int num, int px, int py);
void DrawEPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha);
void DrawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha);
void DrawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);

void GetPicSize(int num, const int* pidx, const uint8_t* ppic, int& w, int& h, int& xs, int& ys);

// 主绘制调度
void Redraw(GuiContext& game);
void RecordFreshScreen(GuiContext& game, int x = 0, int y = 0, int w = 0, int h = 0);
void LoadFreshScreen(GuiContext& game, int x = 0, int y = 0, int w = 0, int h = 0);

// 大地图
void DrawMMap(GuiContext& game);

class WorldMapOverview
{
public:
    WorldMapOverview(int width, int height);
    TPosition screenPosition(int x, int y) const;
    TPosition mapPosition(float x, float y) const;
    void draw(GuiContext& game) const;

private:
    float scale, originX, originY;
};

// 场景
void DrawScene(GuiContext& game);
void DrawScene(GuiContext& game, const SceneImage& image);
void DrawSceneWithoutRole(GuiContext& game);
void DrawSceneWithoutRole(GuiContext& game, int cx, int cy);
void DrawRoleOnScene(GuiContext& game);
void DrawRoleOnScene(GuiContext& game, int cx, int cy);
void DrawRoleOnScene(GuiContext& game, const SceneImage& image, int cx, int cy);
void InitialScene(GuiContext& game);
void InitialScene(GuiContext& game, int onlyvisible);
void InitialScene(GuiContext& game, const SceneImage& image, int onlyvisible);
void ExpandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH);
void ExpandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode);
void LoadScenePart(GuiContext& game, int cx, int cy);
TPosition CalPosOnImage(int x, int y);
TPosition CalLTPosOnImageByCenter(int cx, int cy);

// 战场
void DrawBField(GuiContext& game, int needProgress = 1);
void DrawBfieldWithoutRole(GuiContext& game);
void DrawRoleOnBfield(GuiContext& game, int x, int y, uint32_t mixColor = 0, int mixAlpha = 0, int alpha_ = 75);
struct BattleActorImage;
void DrawBattleActorImage(GuiContext& game, const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor = 0, int mixAlpha = 0, int alpha = 75);
void InitialBFieldImage(GuiContext& game);
void InitialBFieldImage(GuiContext& game, const BattleMapImage& map);
void InitialBFieldPosition(GuiContext& game, const BattleMapImage& map, int x, int y);
void LoadBfieldPart(GuiContext& game, int cx, int cy, int noBuild = 0);
void LoadBFieldPart2(GuiContext& game, int x, int y, int alpha);
struct GuiBattleAim;
void DrawBattleCursor(GuiContext& game, const GuiBattleAim& request, int aimX, int aimY);

// 云、进度条、虚拟按键
void DrawClouds(GuiContext& game);
void DrawProgress(GuiContext& game);
void DrawProgress(GuiContext& game, std::span<const TBattleRole> actors);
void DrawProgress(GuiContext& game, std::span<const TBattleRole> actors, bool progressMode);
void DrawVirtualKey(GuiContext& game);

// 初始化一个位置
void InitialSceneOnePosition(GuiContext& game, int x, int y, int x1, int y1, int w, int h, int depth, int temp);
void InitialSceneOnePosition(GuiContext& game, const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp);

int CalBlock(int x, int y);
