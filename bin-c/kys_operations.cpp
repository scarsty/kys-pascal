#include "kys_operations.h"
#include "kys_runtime.h"
#include "rules/growth_state.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

namespace kysppc
{

static void reArrangeItem(GameRuntime& game, int sort = 0)
{
    std::vector<int> item(game.content.maxItemAmount, -1);
    std::vector<int> amount(726, 0);
    int p = 0;
    for (int i = 0; i < game.content.maxItemAmount; i++)
    {
        if (game.state.inventory[i].Number >= 0 && game.state.inventory[i].Amount > 0)
        {
            if (amount[game.state.inventory[i].Number] == 0) { item[p++] = game.state.inventory[i].Number; }
            amount[game.state.inventory[i].Number] += game.state.inventory[i].Amount;
        }
    }
    if (sort == 0)
    {
        for (int i = 0; i < game.content.maxItemAmount; i++)
        {
            if (i < p)
            {
                game.state.inventory[i].Number = item[i];
                game.state.inventory[i].Amount = amount[item[i]];
            }
            else
            {
                game.state.inventory[i].Number = -1;
                game.state.inventory[i].Amount = 0;
            }
        }
    }
    else
    {
        for (int i = 0; i < game.content.maxItemAmount; i++)
        {
            game.state.inventory[i].Number = -1;
            game.state.inventory[i].Amount = 0;
        }
        int j = 0;
        for (int i = 0; i < (int)amount.size(); i++)
        {
            if (amount[i] > 0)
            {
                game.state.inventory[j].Number = i;
                game.state.inventory[j].Amount = amount[i];
                j++;
            }
        }
    }
}

void removePartyMember(GameState& state, int rnum)
{
    int16_t newlist[6];
    int p = 0;
    for (int i = 0; i < 6; i++)
    {
        newlist[i] = -1;
        if (state.teamList[i] != rnum)
        {
            newlist[p++] = state.teamList[i];
        }
    }
    memcpy(state.teamList, newlist, sizeof(state.teamList));
}

bool isPartyMember(const GameState& state, int role)
{
    return std::find(std::begin(state.teamList), std::end(state.teamList), role) != std::end(state.teamList);
}

void changeInventoryQuantity(GameRuntime& game, int inum, int amount)
{
    if (amount == 0)
    {
        return;
    }
    int i = 0;
    while (i < game.content.maxItemAmount && game.state.inventory[i].Number >= 0)
    {
        if (game.state.inventory[i].Number == inum)
        {
            int previousAmount = game.state.inventory[i].Amount;
            game.state.inventory[i].Amount += amount;
            if (game.state.inventory[i].Amount < 0 && amount >= 0)
            {
                game.state.inventory[i].Amount = 32767;
            }
            if (game.state.inventory[i].Amount < 0 && amount < 0)
            {
                game.state.inventory[i].Amount = 0;
            }
            // Quest handovers must not leave an unowned weapon/armor granting
            // bonuses. Only an actual last-unit removal changes these links;
            // existing save inconsistencies and practice books stay untouched.
            if (amount < 0 && previousAmount > 0 && game.state.inventory[i].Amount == 0 && inum >= 0 && inum < static_cast<int>(std::size(game.state.items)) && game.state.items[inum].ItemType == 1)
            {
                for (auto& role : game.state.roles)
                {
                    for (auto& equipped : role.Equip)
                    {
                        if (equipped == inum)
                        {
                            equipped = -1;
                        }
                    }
                }
                game.state.items[inum].User = -1;
            }
            break;
        }
        i++;
    }
    if (i < game.content.maxItemAmount && game.state.inventory[i].Number < 0)
    {
        game.state.inventory[i].Number = inum;
        game.state.inventory[i].Amount = amount;
    }
    reArrangeItem(game);
}

void learnMagic(GameState& state, int rnum, int magicnum)
{
    for (int i = 0; i < 10; i++)
    {
        if (state.roles[rnum].Magic[i] <= 0 || state.roles[rnum].Magic[i] == magicnum)
        {
            if (state.roles[rnum].Magic[i] > 0)
            {
                state.roles[rnum].MagLevel[i] += 100;
            }
            state.roles[rnum].Magic[i] = magicnum;
            if (state.roles[rnum].MagLevel[i] > 999)
            {
                state.roles[rnum].MagLevel[i] = 999;
            }
            break;
        }
    }
}

void changePersonalItemQuantity(GameRuntime& game, int rnum, int inum, int amount)
{
    rules::growth::checkPersonalItemWrite(game, rnum);
    int found = 0;
    for (int i = 0; i < 4; i++)
    {
        if (game.state.roles[rnum].TakingItem[i] == inum)
        {
            game.state.roles[rnum].TakingItemAmount[i] += amount;
            found = 1;
            break;
        }
    }
    if (!found)
    {
        for (int i = 0; i < 4; i++)
        {
            if (game.state.roles[rnum].TakingItem[i] == -1)
            {
                game.state.roles[rnum].TakingItem[i] = inum;
                game.state.roles[rnum].TakingItemAmount[i] = amount;
                break;
            }
        }
    }
    for (int i = 0; i < 4; i++)
    {
        if (game.state.roles[rnum].TakingItemAmount[i] <= 0)
        {
            game.state.roles[rnum].TakingItem[i] = -1;
            game.state.roles[rnum].TakingItemAmount[i] = 0;
        }
    }
}

void assignEquipment(GameState& state, int role, int itemNumber)
{
    auto& item = state.items[itemNumber];
    auto& recipient = state.roles[role];
    if (item.ItemType == 1)
    {
        const int slot = item.EquipType >= 0 && item.EquipType <= 1 ? item.EquipType : 0;
        if (item.User >= 0) state.roles[item.User].Equip[slot] = -1;
        if (recipient.Equip[slot] >= 0) state.items[recipient.Equip[slot]].User = -1;
        recipient.Equip[slot] = itemNumber;
    }
    else
    {
        if (item.User >= 0) state.roles[item.User].PracticeBook = -1;
        if (recipient.PracticeBook >= 0) state.items[recipient.PracticeBook].User = -1;
        recipient.PracticeBook = itemNumber;
    }
    item.User = role;
}

} // namespace kysppc
