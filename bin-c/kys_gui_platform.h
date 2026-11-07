#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiRenderer;
class GuiResources;
struct TPosition;
struct TBuildInfo;
bool eventFilter(void* p, SDL_Event* e);

// 系统
void changeCol(GuiContext& game);

void getMouseState(GuiResources& gui, int& x, int& y);


void quitConfirm(GuiContext& game);
uint32_t checkBasicEvent(GuiContext& game);
int angleToDirection(GuiResources& gui, double y, double x);



void cleanKeyValue(GuiResources& gui);
bool inReturn(GuiResources& gui, int x, int y);
bool inEscape(GuiResources& gui, int x, int y);
uint32_t inVirtualKey(GuiResources& gui, int x, int y, uint32_t& value);
void getMousePosition(GuiResources& gui, int& x, int& y, int x0, int y0, int yp = 0);
void getMapPositionFromScreen(GuiResources& gui, int& x, int& y, float px, float py, int x0, int y0, int yp = 0);
bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h);
bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h, int& x1, int& y1);

} // namespace kysppc
