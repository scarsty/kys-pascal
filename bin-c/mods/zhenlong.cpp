#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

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

const Definition& zhenlong()
{
    static ZhenlongMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
