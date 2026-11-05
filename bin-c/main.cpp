// main.cpp - 程序入口
// 对应 kys.lpr

#include "kys_main.h"
#include "kys_gui_context.h"
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <exception>

#include "SDL3/SDL_main.h"

int main(int argc, char* argv[])
{
    (void)argv;
    try
    {
        kysppc::run(argc == 2);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "Game startup or execution failed: %s\n", error.what());
    }
    catch (...)
    {
        std::fprintf(stderr, "Game startup or execution failed with an unknown exception\n");
    }
    return EXIT_FAILURE;
}
