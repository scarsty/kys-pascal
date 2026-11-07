#pragma once

// kys_draw.h - 高层绘图：贴图、场景、战场
// 对应 kys_draw.pas

#include "kys_records.h"
#include <string>
#include <span>

namespace kysppc
{
class GuiResources;
struct GuiContext;
class GuiRenderer;
struct SceneImage;
struct BattleMapImage;

// 各类贴图绘制




























void getPicSize(int num, const int* pidx, const uint8_t* ppic, int& w, int& h, int& xs, int& ys);

// 主绘制调度




// 大地图


class WorldMapOverview
{
public:
    WorldMapOverview(int width, int height);
    TPosition screenPosition(int x, int y) const;
    TPosition mapPosition(float x, float y) const;
    void draw(GuiRenderer& game) const;

private:
    float scale, originX, originY;
};

// 场景
















// 战场



struct BattleActorImage;






struct GuiBattleAim;


// 云、进度条、虚拟按键






// 初始化一个位置



int calBlock(int x, int y);

} // namespace kysppc
