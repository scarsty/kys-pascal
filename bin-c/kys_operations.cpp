#include "kys_operations.h"
#include "kys_campaign.h"
#include "kys_party_execution.h"
#include "rules/growth_state.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

namespace kysppc
{

void Campaign::rearrangeInventory(int sort)
{
    std::vector<int> item(content_.maxItemAmount, -1);
    std::vector<int> amount(726, 0);
    int p = 0;
    for (int i = 0; i < content_.maxItemAmount; i++)
    {
        if (state_->inventory[i].Number >= 0 && state_->inventory[i].Amount > 0)
        {
            if (amount[state_->inventory[i].Number] == 0) { item[p++] = state_->inventory[i].Number; }
            amount[state_->inventory[i].Number] += state_->inventory[i].Amount;
        }
    }
    if (sort == 0)
    {
        for (int i = 0; i < content_.maxItemAmount; i++)
        {
            if (i < p)
            {
                state_->inventory[i].Number = item[i];
                state_->inventory[i].Amount = amount[item[i]];
            }
            else
            {
                state_->inventory[i].Number = -1;
                state_->inventory[i].Amount = 0;
            }
        }
    }
    else
    {
        for (int i = 0; i < content_.maxItemAmount; i++)
        {
            state_->inventory[i].Number = -1;
            state_->inventory[i].Amount = 0;
        }
        int j = 0;
        for (int i = 0; i < (int)amount.size(); i++)
        {
            if (amount[i] > 0)
            {
                state_->inventory[j].Number = i;
                state_->inventory[j].Amount = amount[i];
                j++;
            }
        }
    }
}

void Campaign::removePartyMember(int rnum)
{
    int16_t newlist[6];
    int p = 0;
    for (int i = 0; i < 6; i++)
    {
        newlist[i] = -1;
        if (state_->teamList[i] != rnum)
        {
            newlist[p++] = state_->teamList[i];
        }
    }
    memcpy(state_->teamList, newlist, sizeof(state_->teamList));
}

bool Campaign::isPartyMember(int role) const
{
    return std::find(std::begin(state_->teamList), std::end(state_->teamList), role) != std::end(state_->teamList);
}

std::vector<TItemList> Campaign::addPartyMember(int role)
{
    std::vector<TItemList> received;
    for (auto& member : state_->teamList)
        if (member < 0)
        {
            member = role;
            auto& record = state_->roles[role];
            for (int slot = 0; slot < 4; ++slot)
            {
                if (record.TakingItem[slot] >= 0 && record.TakingItemAmount[slot] <= 0)
                    record.TakingItemAmount[slot] = 1;
                if (record.TakingItem[slot] >= 0 && record.TakingItemAmount[slot] > 0)
                {
                    received.push_back({record.TakingItem[slot], record.TakingItemAmount[slot]});
                    changeItemQuantity(record.TakingItem[slot], record.TakingItemAmount[slot]);
                    record.TakingItem[slot] = -1;
                    record.TakingItemAmount[slot] = 0;
                }
            }
            break;
        }
    return received;
}

void Campaign::changeItemQuantity(int inum, int amount)
{
    if (amount == 0)
    {
        return;
    }
    int i = 0;
    while (i < content_.maxItemAmount && state_->inventory[i].Number >= 0)
    {
        if (state_->inventory[i].Number == inum)
        {
            int previousAmount = state_->inventory[i].Amount;
            state_->inventory[i].Amount += amount;
            if (state_->inventory[i].Amount < 0 && amount >= 0)
            {
                state_->inventory[i].Amount = 32767;
            }
            if (state_->inventory[i].Amount < 0 && amount < 0)
            {
                state_->inventory[i].Amount = 0;
            }
            // Quest handovers must not leave an unowned weapon/armor granting
            // bonuses. Only an actual last-unit removal changes these links;
            // existing save inconsistencies and practice books stay untouched.
            if (amount < 0 && previousAmount > 0 && state_->inventory[i].Amount == 0 && inum >= 0 && inum < static_cast<int>(std::size(state_->items)) && state_->items[inum].ItemType == 1)
            {
                for (auto& role : state_->roles)
                {
                    for (auto& equipped : role.Equip)
                    {
                        if (equipped == inum)
                        {
                            equipped = -1;
                        }
                    }
                }
                state_->items[inum].User = -1;
            }
            break;
        }
        i++;
    }
    if (i < content_.maxItemAmount && state_->inventory[i].Number < 0)
    {
        state_->inventory[i].Number = inum;
        state_->inventory[i].Amount = amount;
    }
    rearrangeInventory(0);
}

void Campaign::learnMagic(int rnum, int magicnum)
{
    for (int i = 0; i < 10; i++)
    {
        if (state_->roles[rnum].Magic[i] <= 0 || state_->roles[rnum].Magic[i] == magicnum)
        {
            if (state_->roles[rnum].Magic[i] > 0)
            {
                state_->roles[rnum].MagLevel[i] += 100;
            }
            state_->roles[rnum].Magic[i] = magicnum;
            if (state_->roles[rnum].MagLevel[i] > 999)
            {
                state_->roles[rnum].MagLevel[i] = 999;
            }
            break;
        }
    }
}

void Campaign::changePersonalItemQuantity(int rnum, int inum, int amount)
{
    rules::growth::checkPersonalItemWrite(content_, state_->roles[rnum], rnum);
    int found = 0;
    for (int i = 0; i < 4; i++)
    {
        if (state_->roles[rnum].TakingItem[i] == inum)
        {
            state_->roles[rnum].TakingItemAmount[i] += amount;
            found = 1;
            break;
        }
    }
    if (!found)
    {
        for (int i = 0; i < 4; i++)
        {
            if (state_->roles[rnum].TakingItem[i] == -1)
            {
                state_->roles[rnum].TakingItem[i] = inum;
                state_->roles[rnum].TakingItemAmount[i] = amount;
                break;
            }
        }
    }
    for (int i = 0; i < 4; i++)
    {
        if (state_->roles[rnum].TakingItemAmount[i] <= 0)
        {
            state_->roles[rnum].TakingItem[i] = -1;
            state_->roles[rnum].TakingItemAmount[i] = 0;
        }
    }
}

void Campaign::assignEquipment(int role, int itemNumber)
{
    auto& item = state_->items[itemNumber];
    auto& recipient = state_->roles[role];
    if (item.ItemType == 1)
    {
        const int slot = item.EquipType >= 0 && item.EquipType <= 1 ? item.EquipType : 0;
        if (item.User >= 0) state_->roles[item.User].Equip[slot] = -1;
        if (recipient.Equip[slot] >= 0) state_->items[recipient.Equip[slot]].User = -1;
        recipient.Equip[slot] = itemNumber;
    }
    else
    {
        if (item.User >= 0) state_->roles[item.User].PracticeBook = -1;
        if (recipient.PracticeBook >= 0) state_->items[recipient.PracticeBook].User = -1;
        recipient.PracticeBook = itemNumber;
    }
    item.User = role;
}

} // namespace kysppc
