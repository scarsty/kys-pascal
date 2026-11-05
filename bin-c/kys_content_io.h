#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace kysppc
{
struct GameView;
struct GameContent;
struct GameState;
struct GameRuntime;

char* readFileToBuffer(char* buffer, const std::string& path, int size, int allocate);
void freeFileBuffer(char*& buffer);
int loadIdxGrp(const std::string& indexPath, const std::string& dataPath,
    std::vector<int>& indices, std::vector<uint8_t>& data);
void readGameplayContent(GameContent& content);
void initializeCampaignState(GameState& state, const GameContent& content);
struct ContentFingerprint { uint64_t current = 0, legacy = 0; };
ContentFingerprint fingerprintGameContent(const GameContent& content);

template <class T>
void readBinaryVector(const std::string& path, std::vector<T>& data)
{
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
    {
        data.clear();
        return;
    }
    fseek(file, 0, SEEK_END);
    long bytes = ftell(file);
    rewind(file);
    data.resize(bytes > 0 ? static_cast<size_t>(bytes) / sizeof(T) : 0);
    data.resize(fread(data.data(), sizeof(T), data.size(), file));
    fclose(file);
}

} // namespace kysppc
