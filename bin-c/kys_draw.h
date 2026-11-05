#pragma once

// kys_draw.h - 高层绘图：贴图、场景、战场
// 对应 kys_draw.pas

#include "kys_gui_context.h"
#include <string>
#include <span>

namespace kysppc
{
class GuiResources;
struct GuiContext;
struct SceneImage;
struct BattleMapImage;

// 各类贴图绘制
void drawTitlePic(GuiContext& game, int num, int px, int py);
void drawMPic(GuiContext& game, int num, int px, int py);
void drawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void drawMPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix);
void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh);
void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha);
void drawSPic(GuiContext& game, int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void drawSPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void initialSPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void initialSPic(GuiContext& game, int num, int px, int py, int areaX, int areaY, int areaW, int areaH, int needBlock = 0, int depth = 0, int temp = 0);
void drawHeadPic(GuiContext& game, int num, int px, int py);
void drawHeadPic(GuiContext& game, int num, int px, int py, SDL_Surface* scr);
void drawHeadPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void drawIPic(GuiContext& game, int num, int px, int py);
void drawIPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void drawBPic(GuiContext& game, int num, int px, int py, int shadow);
void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha);
void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void drawBPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void initialBPic(GuiContext& game, int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
void drawEPic(GuiContext& game, int num, int px, int py);
void drawEPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha);
void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
void drawFPic(GuiContext& game, int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
void drawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha);
void drawCPic(GuiContext& game, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);

void getPicSize(int num, const int* pidx, const uint8_t* ppic, int& w, int& h, int& xs, int& ys);

// 主绘制调度
void redraw(GuiContext& game);
void recordFreshScreen(GuiContext& game, int x = 0, int y = 0, int w = 0, int h = 0);
void loadFreshScreen(GuiContext& game, int x = 0, int y = 0, int w = 0, int h = 0);

// 大地图
void drawMMap(GuiContext& game);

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
void drawScene(GuiContext& game);
void drawScene(GuiContext& game, const SceneImage& image);
void drawSceneWithoutRole(GuiContext& game);
void drawSceneWithoutRole(GuiContext& game, int cx, int cy);
void drawRoleOnScene(GuiContext& game);
void drawRoleOnScene(GuiContext& game, int cx, int cy);
void drawRoleOnScene(GuiContext& game, const SceneImage& image, int cx, int cy);
void initialScene(GuiContext& game);
void initialScene(GuiContext& game, int onlyvisible);
void initialScene(GuiContext& game, const SceneImage& image, int onlyvisible);
void expandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH);
void expandGroundOnImg(GuiContext& game, SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode);
void loadScenePart(GuiContext& game, int cx, int cy);
TPosition calPosOnImage(GuiResources& gui, int x, int y);
TPosition calLtPosOnImageByCenter(GuiResources& gui, int cx, int cy);

// 战场
void drawBField(GuiContext& game, int needProgress = 1);
void drawBfieldWithoutRole(GuiContext& game);
void drawRoleOnBfield(GuiContext& game, int x, int y, uint32_t mixColor = 0, int mixAlpha = 0, int alpha_ = 75);
struct BattleActorImage;
void drawBattleActorImage(GuiContext& game, const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor = 0, int mixAlpha = 0, int alpha = 75);
void initialBFieldImage(GuiContext& game);
void initialBFieldImage(GuiContext& game, const BattleMapImage& map);
void initialBFieldPosition(GuiContext& game, const BattleMapImage& map, int x, int y);
void loadBfieldPart(GuiContext& game, int cx, int cy, int noBuild = 0);
void loadBFieldPart2(GuiContext& game, int x, int y, int alpha);
struct GuiBattleAim;
void drawBattleCursor(GuiContext& game, const GuiBattleAim& request, int aimX, int aimY);

// 云、进度条、虚拟按键
void drawClouds(GuiContext& game);
void drawProgress(GuiContext& game);
void drawProgress(GuiContext& game, std::span<const TBattleRole> actors);
void drawProgress(GuiContext& game, std::span<const TBattleRole> actors, bool progressMode);
void drawVirtualKey(GuiContext& game);

// 初始化一个位置
void initialSceneOnePosition(GuiContext& game, int x, int y, int x1, int y1, int w, int h, int depth, int temp);
void initialSceneOnePosition(GuiContext& game, const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp);

int calBlock(int x, int y);

} // namespace kysppc
