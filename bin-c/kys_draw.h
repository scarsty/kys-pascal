#pragma once
#include "kys_records.h"
namespace kysppc
{
class GuiRenderer;
int calBlock(int x, int y);
class WorldMapOverview
{
public:
    WorldMapOverview(int width, int height);
    TPosition screenPosition(int x, int y) const;
    TPosition mapPosition(float x, float y) const;
    void draw(GuiRenderer& renderer) const;
private:
    float scale, originX, originY;
};
}
