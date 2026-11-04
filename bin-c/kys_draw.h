#pragma once

struct GameRuntime;
struct SceneImage;
struct BattleMapImage;
// kys_draw.h - 高层绘图：贴图、场景、战场
// 对应 kys_draw.pas

#include "kys_type.h"
#include <string>
#include <span>

// 各类贴图绘制
void DrawTitlePic(GameRuntime& game, int num, int px, int py);
void DrawMPic(GameRuntime& game, int num, int px, int py);
void DrawMPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawMPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix);
void DrawSPic(GameRuntime& game, int num, int px, int py, int xx, int yy, int xw, int yh);
void DrawSPic(GameRuntime& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha);
void DrawSPic(GameRuntime& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawSPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void InitialSPic(GameRuntime& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void InitialSPic(GameRuntime& game, int num, int px, int py, int areaX, int areaY, int areaW, int areaH, int needBlock = 0, int depth = 0, int temp = 0);
void DrawHeadPic(GameRuntime& game, int num, int px, int py);
void DrawHeadPic(GameRuntime& game, int num, int px, int py, SDL_Surface* scr);
void DrawHeadPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawIPic(GameRuntime& game, int num, int px, int py);
void DrawIPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawBPic(GameRuntime& game, int num, int px, int py, int shadow);
void DrawBPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha);
void DrawBPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawBPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void InitialBPic(GameRuntime& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void DrawEPic(GameRuntime& game, int num, int px, int py);
void DrawEPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawFPic(GameRuntime& game, int headnum, int num, int px, int py, int shadow, int alpha);
void DrawFPic(GameRuntime& game, int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void DrawFPic(GameRuntime& game, int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void DrawCPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha);
void DrawCPic(GameRuntime& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);

void GetPicSize(int num, const int* pidx, const uint8_t* ppic, int& w, int& h, int& xs, int& ys);

// 主绘制调度
void Redraw(GameRuntime& game);
void RecordFreshScreen(GameRuntime& game, int x = 0, int y = 0, int w = 0, int h = 0);
void LoadFreshScreen(GameRuntime& game, int x = 0, int y = 0, int w = 0, int h = 0);

// 大地图
void DrawMMap(GameRuntime& game);

class WorldMapOverview
{
public:
    WorldMapOverview(int width, int height);
    TPosition screenPosition(int x, int y) const;
    TPosition mapPosition(float x, float y) const;
    void draw(GameRuntime& game) const;

private:
    float scale, originX, originY;
};

// 场景
void DrawScene(GameRuntime& game);
void DrawScene(GameRuntime& game, const SceneImage& image);
void DrawSceneWithoutRole(GameRuntime& game);
void DrawSceneWithoutRole(GameRuntime& game, int cx, int cy);
void DrawRoleOnScene(GameRuntime& game);
void DrawRoleOnScene(GameRuntime& game, int cx, int cy);
void DrawRoleOnScene(GameRuntime& game, const SceneImage& image, int cx, int cy);
void InitialScene(GameRuntime& game);
void InitialScene(GameRuntime& game, int onlyvisible);
void InitialScene(GameRuntime& game, const SceneImage& image, int onlyvisible);
void ExpandGroundOnImg(GameRuntime& game, SDL_Surface* img, int imgW, int imgH);
void ExpandGroundOnImg(GameRuntime& game, SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode);
void UpdateScene(GameRuntime& game);
void UpdateScene(GameRuntime& game, int xs, int ys);
void LoadScenePart(GameRuntime& game, int cx, int cy);
TPosition CalPosOnImage(int x, int y);
TPosition CalLTPosOnImageByCenter(int cx, int cy);

// 战场
void DrawBField(GameRuntime& game, int needProgress = 1);
void DrawBfieldWithoutRole(GameRuntime& game);
void DrawRoleOnBfield(GameRuntime& game, int x, int y, uint32_t mixColor = 0, int mixAlpha = 0, int alpha_ = 75);
struct BattleActorImage;
void DrawBattleActorImage(GameRuntime& game, const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor = 0, int mixAlpha = 0, int alpha = 75);
void InitialBFieldImage(GameRuntime& game);
void InitialBFieldImage(GameRuntime& game, const BattleMapImage& map);
void InitialBFieldPosition(GameRuntime& game, int x, int y);
void InitialBFieldPosition(GameRuntime& game, const BattleMapImage& map, int x, int y);
void LoadBfieldPart(GameRuntime& game, int cx, int cy, int noBuild = 0);
void LoadBFieldPart2(GameRuntime& game, int x, int y, int alpha);
struct GuiBattleAim;
void DrawBattleCursor(GameRuntime& game, const GuiBattleAim& request, int aimX, int aimY);

// 云、进度条、虚拟按键
void DrawClouds(GameRuntime& game);
void DrawProgress(GameRuntime& game);
void DrawProgress(GameRuntime& game, std::span<const TBattleRole> actors);
void DrawProgress(GameRuntime& game, std::span<const TBattleRole> actors, bool progressMode);
void DrawVirtualKey(GameRuntime& game);

// 初始化一个位置
void InitialSceneOnePosition(GameRuntime& game, int x, int y, int x1, int y1, int w, int h, int depth, int temp);
void InitialSceneOnePosition(GameRuntime& game, const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp);

int CalBlock(int x, int y);
