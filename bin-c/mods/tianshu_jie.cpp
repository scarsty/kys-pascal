#include "kys_type.h"
#include "kys_runtime.h"
#include "definitions.h"

namespace mods
{
namespace
{
class TianshuJieMod final : public Definition
{
public:
    int version() const override { return 71; }
    const char* name() const override { return "天书劫"; }
    void applyPresentationDefaults(GameRuntime& game) const override
    {
        TitleString = "All Heros in Kam Yung's Stories - Books from Heaven";
        TitlePosition.x = 60;
        TitlePosition.y = 270;
        game.content.MAX_ITEM_AMOUNT = 400;
    }
};
}    //namespace

const Definition& TianshuJie()
{
    static TianshuJieMod mod;
    return mod;
}
}    //namespace mods
