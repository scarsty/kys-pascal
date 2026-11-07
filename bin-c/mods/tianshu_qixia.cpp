#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class TianshuQixiaMod final : public Definition
{
public:
    int version() const override { return 21; }
    const char* name() const override { return "天书奇侠"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - Books", 275, 285, {}, 200}; }
    StartingStatsResult createStartingStats(TRole& role, const std::string&, const RulesRandom& random) const override
    {
        role.Aptitude = 1 + random(100);
        return { };
    }
    bool applySpecialStartingStats(TRole& role, const std::string& input_name) const override
    {
        if (input_name == "古天奇" || input_name == "青狼火花")
        {
            role.MPType = 2;
            role.IncLife = 20;
            role.Aptitude = 100;
            return true;
        }
        return false;
    }
};
}    //namespace

const Definition& tianshuQixia()
{
    static TianshuQixiaMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
