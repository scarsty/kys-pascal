#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class TianshuJieMod final : public Definition
{
public:
    int version() const override { return 71; }
    const char* name() const override { return "天书劫"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - Books from Heaven", 60, 270, {}, 200}; }
};
}    //namespace

const Definition& tianshuJie()
{
    static TianshuJieMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
