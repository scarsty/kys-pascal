#pragma once

struct GameView;

#include <cstdint>
#include <string>
#include <vector>
struct GameRuntime;

char* ReadFileToBuffer(char* buffer, const std::string& path, int size, int allocate);
void FreeFileBuffer(char*& buffer);
int LoadIdxGrp(GameRuntime& game, const std::string& indexPath, const std::string& dataPath,
    std::vector<int>& indices, std::vector<uint8_t>& data);
void ReadGameplayContent(GameRuntime& game);
struct ContentFingerprint { uint64_t current = 0, legacy = 0; };
ContentFingerprint FingerprintGameContent(const GameView& game);
