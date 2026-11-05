#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_gui_path.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_startup.h"
#include "kys_gui_exploration.h"
#include "kys_gui_menu.h"
#include "kys_gui_travel.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <format>
#include <array>
#include <fstream>
#include <filesystem>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace kysppc
{

// 严格按Pascal版: BFS寻路
void findWay(GuiContext& game, int x1, int y1)
{
    int16_t xlist[4097], Ylist[4097];
    int16_t steplist[4097];
    int xinc[4] = { 0, 1, -1, 0 };
    int yinc[4] = { -1, 0, 0, 1 };
    int curgrid = 0, totalgrid = 1;
    xlist[0] = x1;
    Ylist[0] = y1;
    steplist[0] = 0;
    game.navigation->pathCost[x1][y1] = 0;

    while (curgrid < totalgrid)
    {
        int curX = xlist[curgrid];
        int curY = Ylist[curgrid];
        int curstep = steplist[curgrid];
        for (int i = 0; i < 4; i++)
        {
            const int nx = curX + xinc[i], ny = curY + yinc[i];
            const int size = game.view.state.location == 1 ? 64 : 480;
            const bool canwalk = nx >= 0 && nx < size && ny >= 0 && ny < size && game.navigation->pathCost[nx][ny] < 0 &&
                (game.view.state.location == 1 ? canWalkInScene(game.view, curX, curY, nx, ny) : worldPathTilePassable(game.view, nx, ny));
            if (canwalk)
            {
                int nx = curX + xinc[i], ny = curY + yinc[i];
                xlist[totalgrid] = nx;
                Ylist[totalgrid] = ny;
                steplist[totalgrid] = curstep + 1;
                game.navigation->pathCost[nx][ny] = steplist[totalgrid];
                totalgrid++;
                if (totalgrid > 4096)
                {
                    return;
                }
            }
        }
        curgrid++;
        if (game.view.state.location == 0 && curX - game.view.state.worldX > 22 && curY - game.view.state.worldY > 22)
        {
            break;
        }
    }
}

// 严格按Pascal版: 从目标回溯路径
void moveman(GuiContext& game, int x1, int y1, int x2, int y2)
{
    if (game.navigation->pathCost[x2][y2] > 0)
    {
        int xinc[4] = { 0, 1, -1, 0 };
        int yinc[4] = { -1, 0, 0, 1 };
        game.navigation->pathX[0] = x2;
        game.navigation->pathY[0] = y2;
        for (int a = 1; a <= game.navigation->pathCost[x2][y2]; a++)
        {
            for (int i = 0; i < 4; i++)
            {
                int tempx = game.navigation->pathX[a - 1] + xinc[i];
                int tempy = game.navigation->pathY[a - 1] + yinc[i];
                if (tempx >= 0 && tempx < 480 && tempy >= 0 && tempy < 480 && game.navigation->pathCost[tempx][tempy] == game.navigation->pathCost[game.navigation->pathX[a - 1]][game.navigation->pathY[a - 1]] - 1)
                {
                    game.navigation->pathX[a] = tempx;
                    game.navigation->pathY[a] = tempy;
                    break;
                }
            }
        }
    }
}


} // namespace kysppc
