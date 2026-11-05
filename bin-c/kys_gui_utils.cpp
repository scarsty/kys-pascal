#include "kys_gui_context.h"
#include "kys_frontend.h"

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_presenter.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <SDL3_image/SDL_image.h>
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 辅助函数 ----

int drawLength(const std::string& str)
{
    int len = 0;
    int i = 0;
    int slen = (int)str.size();
    while (i < slen)
    {
        int charlen = utf8follow(str[i]);
        len += (charlen >= 3) ? 2 : 1;
        i += charlen;
    }
    return len;
}

int drawLength(const char* p)
{
    if (!p)
    {
        return 0;
    }
    return drawLength(std::string(p));
}

void swap(uint32_t& x, uint32_t& y)
{
    uint32_t t = x;
    x = y;
    y = t;
}

int regionParameter(int x, int x1, int x2)
{
    if (x < x1)
    {
        return x1;
    }
    if (x > x2)
    {
        return x2;
    }
    return x;
}

// Equal-depth entries are swapped by this partition; their order affects overlap.
void quickSortB(TBuildInfo* a, int l, int r)
{
    if (l >= r)
    {
        return;
    }
    int i = l, j = r;
    TBuildInfo pivot = a[(l + r) / 2];
    while (i <= j)
    {
        while (a[i].c < pivot.c)
        {
            i++;
        }
        while (a[j].c > pivot.c)
        {
            j--;
        }
        if (i <= j)
        {
            TBuildInfo tmp = a[i];
            a[i] = a[j];
            a[j] = tmp;
            i++;
            j--;
        }
    }
    if (l < j)
    {
        quickSortB(a, l, j);
    }
    if (i < r)
    {
        quickSortB(a, i, r);
    }
}

void changeCol(GuiContext& game)
{

    uint32_t now = SDL_GetTicks();
    if (game.gui->nightEffect == 1)
    {
        game.gui->nowTime += 0.3;
        if (game.gui->nowTime > 1440)
        {
            game.gui->nowTime = 0;
        }
        double p = game.gui->nowTime / 1440.0;
        if (p > 0.5)
        {
            p = 1.0 - p;
        }
        double p0 = 0.6 + p;
        double p1 = 0.6 + p;
        double p2 = 1.0 - 0.4 / 1.3 + p / 1.3;
        for (int i = 0; i < 256; i++)
        {
            int b = i * 3;
            game.gui->aCol1[b] = (uint8_t)std::min((int)(game.gui->aCol2[b] * p0), 63);
            game.gui->aCol1[b + 1] = (uint8_t)std::min((int)(game.gui->aCol2[b + 1] * p1), 63);
            game.gui->aCol1[b + 2] = (uint8_t)std::min((int)(game.gui->aCol2[b + 2] * p2), 63);
        }
        memcpy(game.gui->aCol, game.gui->aCol1, 768);
    }

    int add0 = 0xE0;
    int len = 8;
    int a = now / 200 % len;
    memcpy(game.gui->aCol + add0 * 3 + a * 3, game.gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(game.gui->aCol + add0 * 3, game.gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);

    add0 = 0xF4;
    len = 9;
    a = now / 200 % len;
    memcpy(game.gui->aCol + add0 * 3 + a * 3, game.gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(game.gui->aCol + add0 * 3, game.gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);
}

// ---- 简繁转换 ----

// ---- 调试 ----

void tic(GuiResources& gui)
{
    gui.timerStart = SDL_GetTicksNS();
}

void toc(GuiResources& gui)
{
    uint64_t now = SDL_GetTicksNS();
    kyslog("toc: %llu ms", (unsigned long long)(now - gui.timerStart) / 1000000);
}

void kyslog(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\n");
    fflush(stderr);
}

bool inRegion(int x1, int y1, int x, int y, int w, int h)
{
    return x1 >= x && x1 < x + w && y1 >= y && y1 < y + h;
}


} // namespace kysppc
