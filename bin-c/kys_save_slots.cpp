#include "kys_backend.h"
#include "kys_content.h"
#include "kys_save_slots.h"
#include "kys_save.h"
#include "kys_native_save.h"
#include <stdexcept>

std::filesystem::path GuiGameSlotPath(const GameView& game, int slot)
{
#ifdef __EMSCRIPTEN__
    const std::filesystem::path directory = "/persist";
#else
    const auto directory = std::filesystem::path(game.content.AppPath) / "save";
#endif
    return directory / ("r" + std::to_string(slot) + ".kys-save");
}
std::filesystem::path GuiGameSlotDisplayPath(const GameView& game, int slot)
{
    const auto current = GuiGameSlotPath(game, slot);
    return std::filesystem::exists(current) ? current : std::filesystem::path(game.content.AppPath) / "save" / ("r" + std::to_string(slot) + ".grp");
}
ActionResult SaveGuiGameSlot(Game& owner, int slot)
{
    const auto game = owner.view();
    if (slot < 1 || slot > 11) return RejectAction("Invalid save slot");
    try
    {
        GameSaveStore store(GuiGameSlotPath(game, slot).parent_path(), false);
        return store.checkpoint(owner, "r" + std::to_string(slot), false).outcome;
    }
    catch (const std::runtime_error& error) { return RejectAction(error.what()); }
}
ActionResult LoadGuiGameSlot(Game& owner, int slot)
{
    const auto game = owner.view();
    if (slot < 1 || slot > 11) return RejectAction("Invalid save slot");
    try
    {
        const auto path = GuiGameSlotPath(game, slot);
        if (!std::filesystem::exists(path))
        {
            const auto imported = ReadNativeGameSave(game, slot);
            return owner.restoreSave(imported);
        }
        GameSaveStore store(path.parent_path(), false);
        return store.checkpoint(owner, "r" + std::to_string(slot), true).outcome;
    }
    catch (const std::runtime_error& error) { return RejectAction(error.what()); }
}
