#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class WeizhengMod final : public Definition
{
public:
    int version() const override { return 51; }
    const char* name() const override { return "魏征"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - An Prime Minister of Tang", {}, {}, {}, 200}; }
    int statusMenuEvent() const override { return 1092; }
    int battleSpecialEvent() const override { return 1077; }
};
}    //namespace

const Definition& weizheng()
{
    static WeizhengMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
