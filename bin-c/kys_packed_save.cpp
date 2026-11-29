#include "kys_packed_save.h"
#include "kys_content.h"
#include "kys_view.h"
#include "rules/growth_state.h"

#include <algorithm>
#include <bit>
#include <fstream>
#include <stdexcept>

namespace kysppc
{

namespace fs = std::filesystem;
namespace
{
static_assert(std::endian::native == std::endian::little);
void readBytes(std::istream& input, void* destination, size_t bytes)
{
    input.read(static_cast<char*>(destination), bytes);
    if (!input) throw std::runtime_error("Incomplete packed save");
}
void writeBytes(std::ostream& output, const void* source, size_t bytes)
{
    output.write(static_cast<const char*>(source), bytes);
    if (!output) throw std::runtime_error("Cannot write packed save");
}
std::array<fs::path, 3> recordPaths(const fs::path& directory, int slot)
{
    if (slot == 0) return {directory / "ranger.grp", directory / "allsin.grp", directory / "alldef.grp"};
    return packedSlotPaths(directory, slot);
}
}
std::array<fs::path, 3> packedSlotPaths(const fs::path& directory, int slot)
{
    if (slot < 1 || slot > 11) throw std::runtime_error("Save slot must be 1..11");
    const auto suffix = std::to_string(slot) + ".grp";
    return {directory / ("r" + suffix), directory / ("s" + suffix), directory / ("d" + suffix)};
}
std::array<int, 6> readPackedRecordLayout(const GameContent& content)
{
    std::array<int, 6> offsets{};
    std::ifstream input(fs::path(content.appPath) / "save/ranger.idx", std::ios::binary);
    readBytes(input, offsets.data(), sizeof(offsets));
    if (input.peek() != std::char_traits<char>::eof() || content.maxItemAmount < 0 ||
        offsets[0] != 36 + content.maxItemAmount * sizeof(TItemList))
        throw std::runtime_error("Invalid ranger.idx inventory header");
    for (int i = 0; i < 5; ++i)
    {
        const int64_t length = int64_t(offsets[i + 1]) - offsets[i];
        if (length < 0 || length % RecordStrides[i] || length / RecordStrides[i] > RecordCapacities[i])
            throw std::runtime_error("Invalid ranger.idx section sizes");
    }
    return offsets;
}
PackedCampaign readPackedCampaign(const GameContent& content, const CampaignData& settings, const fs::path& directory, int slot)
{
    const auto offsets = readPackedRecordLayout(content);
    const int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
    const auto paths = recordPaths(directory, slot);
    const std::array<uintmax_t, 3> sizes{static_cast<uintmax_t>(offsets[5]), uintmax_t(scenes) * 49152, uintmax_t(scenes) * 4400};
    // Check all files before decoding. Checked reads also catch later truncation.
    std::array<std::ifstream, 3> inputs;
    for (size_t i = 0; i < paths.size(); ++i)
    {
        inputs[i].open(paths[i], std::ios::binary | std::ios::ate);
        if (!inputs[i] || inputs[i].tellg() < 0 || uintmax_t(inputs[i].tellg()) != sizes[i])
            throw std::runtime_error("Missing or incomplete packed save: " + paths[i].filename().string());
        inputs[i].seekg(0);
    }
    PackedCampaign loaded;
    auto& s = *loaded.records;
    s.ruleConfig = settings.ruleConfig;
    s.semiRealTime = settings.semiRealTime;
    s.expRate = settings.expRate;
    s.maxAddPro = settings.maxAddPro;
    s.roleCount = (offsets[1] - offsets[0]) / sizeof(TRole);
    s.itemCount = (offsets[2] - offsets[1]) / sizeof(TItem);
    s.sceneAmount = scenes;
    s.magicCount = (offsets[4] - offsets[3]) / sizeof(TMagic);
    s.inventory.resize(content.maxItemAmount);
    readBytes(inputs[0], &loaded.position, sizeof(loaded.position));
    readBytes(inputs[0], s.teamList, sizeof(s.teamList));
    readBytes(inputs[0], s.inventory.data(), s.inventory.size() * sizeof(TItemList));
    const std::array<void*, 5> sections{s.roles, s.items, s.scenes, s.magics, s.shops};
    for (size_t i = 0; i < sections.size(); ++i) readBytes(inputs[0], sections[i], offsets[i + 1] - offsets[i]);
    readBytes(inputs[1], s.sceneTiles, sizes[1]);
    readBytes(inputs[2], s.sceneEvents, sizes[2]);
    // Packed record contents are trusted player data.
    rules::growth::prepareLoadedRoles(content, s.ruleConfig.growthMode, {s.roles, size_t(s.roleCount)});
    return loaded;
}
void writePackedCampaign(const GameView& game, const fs::path& directory, int slot)
{
    const auto offsets = readPackedRecordLayout(game.content);
    const auto paths = recordPaths(directory, slot);
    const auto& s = game.state;
    if (s.campaign.inventory.size() != game.content.maxItemAmount ||
        s.campaign.roleCount != (offsets[1] - offsets[0]) / sizeof(TRole) ||
        s.campaign.itemCount != (offsets[2] - offsets[1]) / sizeof(TItem) ||
        s.campaign.sceneAmount != (offsets[3] - offsets[2]) / sizeof(TScene) ||
        s.campaign.magicCount != (offsets[4] - offsets[3]) / sizeof(TMagic))
        throw std::runtime_error("Packed record counts differ from ranger.idx");
    const PackedPosition position{s.exploration.inShip, int16_t(s.control.location == 1 ? s.exploration.currentScene + 1 : 0),
        s.exploration.worldY, s.exploration.worldX, s.exploration.sceneY, s.exploration.sceneX, s.exploration.worldFacing, s.exploration.shipX, s.exploration.shipY, s.exploration.shipX1, s.exploration.shipY1, s.exploration.shipFace};
    fs::create_directories(directory);
    std::array<fs::path, 3> temporary, previous;
    std::array<bool, 3> backedUp{}, installed{};
    for (size_t i = 0; i < paths.size(); ++i)
    {
        temporary[i] = paths[i]; temporary[i] += ".tmp";
        previous[i] = paths[i]; previous[i] += ".bak";
    }
    try
    {
        std::array<std::ofstream, 3> outputs;
        for (size_t i = 0; i < paths.size(); ++i)
        {
            outputs[i].open(temporary[i], std::ios::binary | std::ios::trunc);
            if (!outputs[i]) throw std::runtime_error("Cannot stage packed save");
        }
        writeBytes(outputs[0], &position, sizeof(position));
        writeBytes(outputs[0], s.campaign.teamList, sizeof(s.campaign.teamList));
        writeBytes(outputs[0], s.campaign.inventory.data(), s.campaign.inventory.size() * sizeof(TItemList));
        const std::array<const void*, 5> sections{s.campaign.roles, s.campaign.items, s.campaign.scenes, s.campaign.magics, s.campaign.shops};
        for (size_t i = 0; i < sections.size(); ++i) writeBytes(outputs[0], sections[i], offsets[i + 1] - offsets[i]);
        writeBytes(outputs[1], s.campaign.sceneTiles, size_t(s.campaign.sceneAmount) * 49152);
        writeBytes(outputs[2], s.campaign.sceneEvents, size_t(s.campaign.sceneAmount) * 4400);
        for (auto& output : outputs)
        {
            output.close();
            if (!output) throw std::runtime_error("Cannot finish packed save");
        }
        // Roll back earlier replacements if any file cannot be installed.
        for (size_t i = 0; i < paths.size(); ++i)
        {
            if (fs::exists(paths[i]))
            {
                if (fs::exists(previous[i])) throw std::runtime_error("Unrecovered packed save backup: " + previous[i].string());
                fs::rename(paths[i], previous[i]);
                backedUp[i] = true;
            }
            fs::rename(temporary[i], paths[i]);
            installed[i] = true;
        }
    }
    catch (...)
    {
        std::error_code ignored;
        for (size_t i = paths.size(); i-- > 0;)
        {
            if (installed[i]) fs::remove(paths[i], ignored);
            if (backedUp[i]) fs::rename(previous[i], paths[i], ignored);
            fs::remove(temporary[i], ignored);
        }
        throw;
    }
    for (size_t i = 0; i < paths.size(); ++i)
        if (backedUp[i]) { std::error_code ignored; fs::remove(previous[i], ignored); }
}

} // namespace kysppc
