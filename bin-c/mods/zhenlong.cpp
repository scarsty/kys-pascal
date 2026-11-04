#include "kys_runtime.h"
#include "definitions.h"

namespace mods
{
namespace
{
class ZhenlongMod final : public Definition
{
public:
    int version() const override { return 81; }
    const char* name() const override { return "真龙觉醒"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - Awaking of Dragons", 200, 250, {}, 999}; }
};
}    //namespace

const Definition& Zhenlong()
{
    static ZhenlongMod mod;
    return mod;
}
}    //namespace mods
