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
int regionParameter(int x, int x1, int x2);
void quickSortB(TBuildInfo* a, int l, int r);

// 文字辅助
int drawLength(const std::string& str);
int drawLength(const char* p);
int utf8follow(char c1);
void swap(uint32_t& x, uint32_t& y);

// 简繁转换

// 调试
void tic(GuiResources& gui);
void toc(GuiResources& gui);
void kyslog(const char* fmt, ...);

bool inRegion(int x1, int y1, int x, int y, int w, int h);



} // namespace kysppc
