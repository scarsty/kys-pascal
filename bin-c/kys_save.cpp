#include "kys_save.h"
#include "kys_state.h"
#include "kys_main.h"

namespace fs = std::filesystem;
namespace
{
void Require(bool condition, const std::string& reason)
{
    if (!condition) throw std::runtime_error(reason);
}
}
struct GameSaveStore::Impl
{
    bool allowLegacyCheckpoints = false, legacyCheckpointLineage = false;
    fs::path saveDirectory;
    uint64_t contentIdentity = 0, legacyContentIdentity = 0;
    std::map<std::string, std::shared_ptr<GameState>> checkpoints;
    void fingerprintContent()
    {
        auto offsets = ReadNativeRecordLayout();
        int scenes = SceneAmount;
        for (auto [file, expected] :
             std::initializer_list<std::pair<const char *, uintmax_t>>{{"save/ranger.grp", static_cast<uintmax_t>(offsets[5])},
                                                                       {"save/allsin.grp", static_cast<uintmax_t>(scenes) * 49152},
                                                                       {"save/alldef.grp", static_cast<uintmax_t>(scenes) * 4400}})
        {
            Require(fs::file_size(fs::path(AppPath) / file) == expected, std::string("Unexpected size: ") + file);
        }
        contentIdentity = 14695981039346656037ull;
        for (const char *file : {"kysmod.ini", "save/ranger.idx", "save/ranger.grp", "save/allsin.grp", "save/alldef.grp",
                                 "resource/kdef.idx", "resource/kdef.grp", "resource/talk.idx", "resource/talk.grp", "resource/war.sta",
                                 "resource/warfld.idx", "resource/warfld.grp"})
        {
            std::ifstream input(fs::path(AppPath) / file, std::ios::binary);
            Require(input.good(), "Cannot fingerprint mod files");
            char buffer[16384];
            while (input.read(buffer, sizeof(buffer)) || input.gcount())
            {
                for (int i = 0; i < input.gcount(); ++i)
                {
                    contentIdentity ^= static_cast<unsigned char>(buffer[i]);
                    contentIdentity *= 1099511628211ull;
                }
            }
        }
        legacyContentIdentity = contentIdentity;
        for (const char *file : {"list/leave.bin", "list/effect.bin", "list/levelup.bin", "list/match.bin", "resource/earth.002",
                                 "resource/surface.002", "resource/building.002", "resource/buildx.002", "resource/buildy.002"})
        {
            for (const char *p = file; *p; ++p)
            {
                contentIdentity ^= static_cast<unsigned char>(*p);
                contentIdentity *= 1099511628211ull;
            }
            contentIdentity ^= fs::file_size(fs::path(AppPath) / file);
            contentIdentity *= 1099511628211ull;
            std::ifstream input(fs::path(AppPath) / file, std::ios::binary);
            Require(input.good(), std::string("Cannot fingerprint gameplay file: ") + file);
            char buffer[16384];
            while (input.read(buffer, sizeof(buffer)) || input.gcount())
            {
                for (int i = 0; i < input.gcount(); ++i)
                {
                    contentIdentity ^= static_cast<unsigned char>(buffer[i]);
                    contentIdentity *= 1099511628211ull;
                }
            }
        }
    }

};

GameSaveStore::GameSaveStore(const fs::path& directory, bool allowLegacy) : impl(std::make_unique<Impl>())
{
    impl->saveDirectory = directory;
    impl->allowLegacyCheckpoints = allowLegacy;
}
GameSaveStore::~GameSaveStore() = default;
bool GameSaveStore::legacyLineage() const { return impl->legacyCheckpointLineage; }

CheckpointReport GameSaveStore::checkpoint(const std::string &label, bool load)
{
    auto &runtime = *impl;
    CheckpointReport rejected{label, load ? "load" : "save", 0, runtime.legacyCheckpointLineage, {}, {}};
    if (Where != 0 && Where != 1)
    {
        rejected.outcome = RejectAction("Checkpoints require an idle scene/world state");
        return rejected;
    }
    if (label.empty() || label.size() > 64 ||
        label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    {
        rejected.outcome = RejectAction("Checkpoint label must be 1..64 ASCII letters/digits/underscore/hyphen");
        return rejected;
    }
    if (!runtime.contentIdentity) runtime.fingerprintContent();
    if (!load)
    {
        if (runtime.checkpoints.size() >= 12 && !runtime.checkpoints.contains(label) && runtime.saveDirectory.empty())
        {
            rejected.outcome = RejectAction("At most 12 memory-only checkpoints; use --save-dir for campaign branches");
            return rejected;
        }
        auto snapshot = std::make_shared<GameState>();
        snapshot->legacyLineage = runtime.legacyCheckpointLineage;
        if (!runtime.saveDirectory.empty())
        {
            fs::create_directories(runtime.saveDirectory);
            snapshot->file(runtime.saveDirectory / (label + ".kys-save"), runtime.contentIdentity, false);
        }
        if (runtime.checkpoints.size() >= 12 && !runtime.checkpoints.contains(label))
            runtime.checkpoints.erase(runtime.checkpoints.begin());
        runtime.checkpoints[label] = std::move(snapshot);
    }
    else
    {
        if (!runtime.checkpoints.contains(label) && !runtime.saveDirectory.empty())
        {
            if (!fs::exists(runtime.saveDirectory / (label + ".kys-save")))
            {
                rejected.outcome = RejectAction("Unknown checkpoint");
                return rejected;
            }
            auto snapshot = std::make_shared<GameState>();
            snapshot->file(runtime.saveDirectory / (label + ".kys-save"), runtime.contentIdentity, true, runtime.legacyContentIdentity,
                           runtime.allowLegacyCheckpoints);
            if (runtime.checkpoints.size() >= 12) runtime.checkpoints.erase(runtime.checkpoints.begin());
            runtime.checkpoints[label] = std::move(snapshot);
        }
        if (!runtime.checkpoints.contains(label))
        {
            rejected.outcome = RejectAction("Unknown checkpoint");
            return rejected;
        }
        runtime.checkpoints.at(label)->restore(true);
        runtime.legacyCheckpointLineage = runtime.checkpoints.at(label)->legacyLineage;
    }
    return {label,
            load ? "load" : "save",
            runtime.checkpoints.at(label)->sourceVersion,
            runtime.legacyCheckpointLineage,
            ObserveGame(true, false, runtime.legacyCheckpointLineage),
            runtime.saveDirectory.empty() ? "in memory; use --save-dir for durable checkpoints" : runtime.saveDirectory.generic_string()};
}

