#pragma once

namespace kysppc
{
struct GameState;
struct GameRuntime;

bool isPartyMember(const GameState& state, int role);
void removePartyMember(GameState& state, int role);
void changeInventoryQuantity(GameRuntime& game, int item, int amount);
void changePersonalItemQuantity(GameRuntime& game, int role, int item, int amount);
void learnMagic(GameState& state, int role, int magic);
// The caller must validate the role, equipment or book type, and existing assignments first.
void assignEquipment(GameState& state, int role, int item);

} // namespace kysppc
