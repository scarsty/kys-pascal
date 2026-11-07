#include "kys_party_execution.h"
#include "definitions.h"
#include <array>

namespace kysppc
{

namespace mods
{
const Definition& find(int version)
{
    using Factory = const Definition& (*)();
    static constexpr std::array<Factory, 14> definitions{
        base, xiaozhu, dragon, tianshuQixia, boluoSanguo, xiaomeng, zaizhan,
        ptt, weizheng, tianshuJie, shakeWorld, zhenlong, wenqing, other
    };
    for (auto definition : definitions)
    {
        const auto& mod = definition();
        if (mod.version() == version) return mod;
    }
    return unspecified(version);
}
}    //namespace mods

} // namespace kysppc
