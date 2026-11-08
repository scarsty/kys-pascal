#include "kys_gui_context.h"
#include <SDL3/SDL_main.h>
#include <iostream>

using namespace kysppc;
using namespace std::chrono_literals;

// This uses the same dialogue, menu and timer implementations as the game.
UiTask<int> shopFlow(GuiSession& ui)
{
    co_await ui.dialogue("Would you like to buy something?");
    const auto choice = co_await ui.menu({"Buy", "Leave"});
    if (choice == 0)
    {
        co_await ui.dialogue("Thank you! The next pause uses an Asio timer.");
        co_await ui.delay(300ms);
        co_await ui.fade(true);
        co_await ui.dialogue("Finished. Press a key to close the example.");
    }
    co_return choice;
}

int main(int argc, char** argv)
{
    try
    {
        Game game(argc > 1 ? argv[1] : ".");
        GuiSession ui(game);
        ui.initialize();
        const auto choice = ui.runFlow(shopFlow(ui));
        std::cout << "Coroutine flow returned " << choice << '\n';
        return 0;
    }
    catch (const GuiExit&) { return 0; }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
