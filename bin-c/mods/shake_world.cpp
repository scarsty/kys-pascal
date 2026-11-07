#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class ShakeWorldMod final : public Definition
{
public:
    int version() const override { return 72; }
    const char* name() const override { return "Shake the World"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - Shake the World", {}, {}, {}, 200}; }
};
}    //namespace

const Definition& shakeWorld()
{
    static ShakeWorldMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
