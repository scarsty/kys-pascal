#pragma once
#include "kys_records.h"
namespace kysppc
{
class GuiRenderer;
void getPicSize(int num, const int* offsets, const uint8_t* bytes, int& width, int& height, int& x, int& y);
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
