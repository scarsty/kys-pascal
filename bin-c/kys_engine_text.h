#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TPosition;
struct TBuildInfo;
// 文字
void drawText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color);
void drawEngText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color);
void drawShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawEngShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawBig5Text(GuiContext& game, const char* str, int xPos, int yPos, uint32_t color);
void drawBig5ShadowText(GuiContext& game, const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2);
void drawTextWithRect(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
void drawTextWithRectNoUpdate(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);


} // namespace kysppc
