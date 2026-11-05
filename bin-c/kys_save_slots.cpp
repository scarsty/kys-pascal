#include "kys_backend.h"
#include "kys_content.h"
#include "kys_save_slots.h"
#include "kys_save.h"
#include "kys_native_save.h"
#include <stdexcept>

namespace kysppc
{

std::filesystem::path guiGameSlotPath(const GameView& game, int slot)
{
#ifdef __EMSCRIPTEN__
    const std::filesystem::path directory = "/persist";
#else
    const auto directory = std::filesystem::path(game.content.appPath) / "save";
#endif
    return directory / ("r" + std::to_string(slot) + ".kys-save");
}
std::filesystem::path guiGameSlotDisplayPath(const GameView& game, int slot)
{
    const auto current = guiGameSlotPath(game, slot);
    return std::filesystem::exists(current) ? current : std::filesystem::path(game.content.appPath) / "save" / ("r" + std::to_string(slot) + ".grp");
}
ActionResult saveGuiGameSlot(Game& owner, int slot)
{
    const auto game = owner.view();
    if (slot < 1 || slot > 11) return rejectAction("Invalid save slot");
    try
    {
        GameSaveStore store(guiGameSlotPath(game, slot).parent_path(), false);
        return store.checkpoint(owner, "r" + std::to_string(slot), false).outcome;
    }
    catch (const std::runtime_error& error) { return rejectAction(error.what()); }
}
ActionResult loadGuiGameSlot(Game& owner, int slot)
{
    const auto game = owner.view();
    if (slot < 1 || slot > 11) return rejectAction("Invalid save slot");
    try
    {
        const auto path = guiGameSlotPath(game, slot);
        if (!std::filesystem::exists(path))
        {
            const auto imported = readNativeGameSave(game, slot);
            return owner.restoreSave(imported);
        }
        GameSaveStore store(path.parent_path(), false);
        return store.checkpoint(owner, "r" + std::to_string(slot), true).outcome;
    }
    catch (const std::runtime_error& error) { return rejectAction(error.what()); }
}

} // namespace kysppc
