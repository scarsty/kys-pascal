#pragma once

struct GameView;

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
struct GameRuntime;

char* ReadFileToBuffer(char* buffer, const std::string& path, int size, int allocate);
void FreeFileBuffer(char*& buffer);
int LoadIdxGrp(const std::string& indexPath, const std::string& dataPath,
    std::vector<int>& indices, std::vector<uint8_t>& data);
void ReadGameplayContent(GameRuntime& game);
struct ContentFingerprint { uint64_t current = 0, legacy = 0; };
ContentFingerprint FingerprintGameContent(const GameView& game);

template <class T>
void ReadBinaryVector(const std::string& path, std::vector<T>& data)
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
