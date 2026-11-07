#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class WenqingMod final : public Definition
{
public:
    int version() const override { return 91; }
    const char* name() const override { return "问情"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - What's Loving", {}, {}, {}, 200}; }
    bool renameHomeScene() const override { return false; }
};
}    //namespace

const Definition& wenqing()
{
    static WenqingMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
