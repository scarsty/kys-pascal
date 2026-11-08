#include "kys_backend.h"
#include "kys_save.h"
#include "kys_save_slots.h"
namespace kysppc
{
CheckpointReport GameSaveStore::checkpoint(Game& game, int slot, bool load)
{
    const auto directory = directory_.empty() ? gameSlotDirectory(game.view()) : directory_;
    auto outcome = load ? game.loadSlot(directory, slot) : game.saveSlot(directory, slot);
    return {slot, load ? "load" : "save", game.observe(), directory.generic_string(), std::move(outcome)};
}
} // namespace kysppc
