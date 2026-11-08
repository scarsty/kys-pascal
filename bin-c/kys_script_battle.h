#pragma once
#include "kys_battle.h"
namespace kysppc
{
class ScriptBattleAccess
{
    BattleSystem& battle_;
public:
    explicit ScriptBattleAccess(BattleSystem& battle) : battle_(battle) {}
    TBattleRole& actor(int index) const { return battle_.data_->battleRoles[index]; }
    void markRectangle(int x1, int y1, int x2, int y2, int value) const
    {
        for (int x = x1; x <= x2; ++x)
            for (int y = y1; y <= y2; ++y) battle_.data_->battleField[4][x][y] = value;
    }
};
}
