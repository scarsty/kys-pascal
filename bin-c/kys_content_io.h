#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

namespace kysppc
{
struct GameView;
struct GameContent;
struct GameState;
struct GameRuntime;

// Missing files and unread bytes leave the destination unchanged.
void readFileInto(std::span<std::byte> buffer, const std::string& path);
int loadIdxGrp(const std::string& indexPath, const std::string& dataPath,
    std::vector<int>& indices, std::vector<uint8_t>& data);
void readGameplayContent(GameContent& content);
void initializeCampaignState(GameState& state, const GameContent& content);
struct ContentFingerprint { uint64_t current = 0, legacy = 0; };
ContentFingerprint fingerprintGameContent(const GameContent& content);

template <class T>
std::vector<T> readBinaryVector(const std::string& path)
{
    static_assert(std::is_trivially_copyable_v<T>);
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path.c_str(), "rb"), &fclose);
    std::vector<T> data;
    if (!file)
    {
        return data;
    }
    fseek(file.get(), 0, SEEK_END);
    long bytes = ftell(file.get());
    rewind(file.get());
    data.resize(bytes > 0 ? static_cast<size_t>(bytes) / sizeof(T) : 0);
    data.resize(fread(data.data(), sizeof(T), data.size(), file.get()));
    return data;
}

}    // namespace kysppc
