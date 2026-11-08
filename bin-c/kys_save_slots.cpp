#include "kys_backend.h"
#include "kys_content.h"
#include "kys_save_slots.h"
#include "kys_packed_save.h"
#include "kys_character.h"
namespace kysppc
{
ActionResult evaluateGameSave(const GameStateView& state)
{
    if (!state.campaignStarted) return rejectAction("Start a campaign before saving");
    if (state.location != 0 && state.location != 1) return rejectAction("Saving requires an idle world or scene");
    if (state.location == 1 && (state.currentScene < 0 || state.currentScene >= state.sceneAmount))
        return rejectAction("Invalid current scene");
    if (state.currentEvent >= 0 || hasAutomaticWork(state) || needsGameInput(state))
        return rejectAction("Finish the active event or game operation before saving");
    return {};
}
std::filesystem::path gameSlotDirectory(const GameView& game)
{
#ifdef __EMSCRIPTEN__
    return "/persist";
#else
    return std::filesystem::path(game.content.appPath) / "save";
#endif
}
std::filesystem::path gameSlotPath(const GameView& game, int slot)
{
    return packedSlotPaths(gameSlotDirectory(game), slot)[0];
}
ActionResult saveGameSlot(Game& game, int slot) { return game.saveSlot(gameSlotDirectory(game.view()), slot); }
ActionResult loadGameSlot(Game& game, int slot) { return game.loadSlot(gameSlotDirectory(game.view()), slot); }
} // namespace kysppc
