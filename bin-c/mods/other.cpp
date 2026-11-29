#include "kys_campaign.h"
#include "kys_content.h"
#include "definitions.h"
#include <map>

namespace kysppc
{

namespace mods
{
namespace
{
class OtherMod final : public Definition
{
public:
    int version() const override { return 100; }
    const char* name() const override { return "其他"; }
    PresentationDefaults presentationDefaults() const override { return {{}, {}, 270, {}, 200}; }
    bool applySpecialStartingStats(TRole& role, const std::string& name) const override { return applyBaseStartingStats(role, name); }
    void finishCharacterCreation(Campaign& campaign, const GameContent& content, const std::string& name, uint32_t seed) const override { applyBaseCharacterSetup(campaign, name, seed); }
};

class UnspecifiedMod final : public Definition
{
    int id;
public:
    explicit UnspecifiedMod(int version) : id(version) { }
    int version() const override { return id; }
    const char* name() const override { return "未指定 MOD"; }
    PresentationDefaults presentationDefaults() const override { return {{}, {}, 270, {}, 200}; }
};
}    //namespace

const Definition& other()
{
    static OtherMod mod;
    return mod;
}

const Definition& unspecified(int version)
{
    static std::map<int, UnspecifiedMod> definitions;
    return definitions.try_emplace(version, version).first->second;
}
}    //namespace mods

} // namespace kysppc
