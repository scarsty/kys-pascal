#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_effects.h"
#include "kys_event.h"
#include "kys_text.h"
#include <algorithm>

namespace
{
ActionResult ExplorationAvailability(const GameRuntime& game)
{
    const auto& s = game.state;
    if (s.Where != 0 && s.Where != 1) return RejectAction("Action requires a world or scene");
    if (s.CurEvent >= 0 || HasAutomaticWork(s) || NeedsGameInput(s))
        return RejectAction("Finish the active event or game operation first");
    return {};
}
std::vector<PartyMemberChoice> PartyMembers(const GameRuntime& game)
{
    std::vector<PartyMemberChoice> result;
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.TeamList[slot];
        if (role >= 0 && role < game.state.RoleCount)
            result.push_back({slot, role, cp950toutf8(game.state.Rrole[role].Name, sizeof(game.state.Rrole[role].Name))});
    }
    return result;
}
}
ActionResult EvaluateItemUse(const GameRuntime& game, int item)
{
    auto availability = ExplorationAvailability(game);
    if (!availability.accepted) return availability;
    if (item < 0 || item >= game.state.ItemCount || OwnedItemQuantity(game, item) <= 0) return RejectAction("Item is not owned");
    return {};
}
ItemUseChoices QueryItemUse(const GameRuntime& game, int item)
{
    ItemUseChoices result;
    result.item = item;
    result.availability = EvaluateItemUse(game, item);
    if (!result.availability.accepted) return result;
    const auto& s = game.state;
    const auto& record = s.Ritem[item];
    result.type = record.ItemType;
    if (result.type < 0 || result.type > 4)
    {
        result.availability = RejectAction("Unknown item type");
        return result;
    }
    result.needsRecipient = result.type >= 1 && result.type <= 3;
    result.requiresReplacement = (result.type == 1 || result.type == 2) && record.User >= 0;
    if (result.requiresReplacement && record.User >= s.RoleCount)
    {
        result.availability = RejectAction("Item has an invalid current user");
        return result;
    }
    for (const auto& member : PartyMembers(game))
        if (result.needsRecipient)
        {
            auto eligibility = result.type == 3 || CanEquip(game, member.role, item)
                ? ActionResult{} : RejectAction("Role does not meet item requirements");
            const int slot = record.EquipType == 1 ? 1 : 0;
            if ((result.type == 1 && s.Rrole[member.role].Equip[slot] >= s.ItemCount) ||
                (result.type == 2 && s.Rrole[member.role].PracticeBook >= s.ItemCount))
                eligibility = RejectAction("Role has an invalid assigned item");
            const bool transformation = eligibility.accepted && result.type != 3 && (item == 78 || item == 93) && s.Rrole[member.role].Sexual != 2;
            result.recipients.push_back({member, std::move(eligibility), transformation});
        }
    if (result.type == 0)
    {
        if (record.Unknown7 > 0) result.script = record.Unknown7;
        else if (s.Where == 1)
        {
            constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
            if (s.SFace < 0 || s.SFace > 3) { result.availability = RejectAction("Invalid facing"); return result; }
            const int x = s.Sx + dx[s.SFace], y = s.Sy + dy[s.SFace];
            if (x >= 0 && x < 64 && y >= 0 && y < 64)
            {
                const int event = s.SData[s.CurScene][3][x][y];
                if (event >= 0 && event < 200 && s.DData[s.CurScene][event][3] >= 0)
                {
                    result.event = event;
                    result.script = s.DData[s.CurScene][event][3];
                }
            }
        }
        if (result.script >= static_cast<int>(game.content.KIdx.size()))
            result.availability = RejectAction("Item script is unavailable");
    }
    return result;
}
ActionResult EvaluateItemUse(const GameRuntime& game, const UseItemAction& action)
{
    const auto choices = QueryItemUse(game, action.item);
    if (!choices.availability.accepted) return choices.availability;
    if (!choices.needsRecipient) return {};
    const auto recipient = std::find_if(choices.recipients.begin(), choices.recipients.end(),
        [&](const auto& entry) { return entry.member.role == action.recipient; });
    if (recipient == choices.recipients.end()) return RejectAction("Choose a party member as recipient");
    if (!recipient->eligibility.accepted) return recipient->eligibility;
    if (choices.requiresReplacement && !action.replaceExisting) return RejectAction("Confirm replacing the item's current user");
    if (recipient->requiresTransformation && !action.acceptTransformation) return RejectAction("Confirm the required character transformation");
    return {};
}
ActionResult ExecuteItemUse(GameRuntime& game, const UseItemAction& action)
{
    auto evaluation = EvaluateItemUse(game, action);
    if (!evaluation.accepted) return evaluation;
    const auto choices = QueryItemUse(game, action.item);
    auto& s = game.state;
    auto& item = s.Ritem[action.item];
    s.CurItem = action.item;
    if (choices.type == 0)
    {
        if (choices.script >= 0)
        {
            if (choices.event >= 0) { s.CurEvent = choices.event; s.Cx = s.Sx; s.Cy = s.Sy; }
            PushScriptFrame(game, choices.script);
            s.scriptContinuation.frames.back().returnEvent = -1;
        }
        return {};
    }
    if (choices.type == 4) return {true, ActionStatus::NoEffect, "Hidden weapons require battle"};
    auto& recipient = s.Rrole[action.recipient];
    if (choices.type == 3)
    {
        const auto before = recipient;
        EatOneItem(game, action.recipient, action.item);
        instruct_32(game, action.item, -1);
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, action.recipient, recipient, 1,
            cp950toutf8(item.Name, sizeof(item.Name)), before});
        return {};
    }
    if ((action.item == 78 || action.item == 93) && recipient.Sexual != 2) recipient.Sexual = 2;
    if (choices.type == 1)
    {
        const int slot = item.EquipType >= 0 && item.EquipType <= 1 ? item.EquipType : 0;
        if (item.User >= 0) s.Rrole[item.User].Equip[slot] = -1;
        if (recipient.Equip[slot] >= 0) s.Ritem[recipient.Equip[slot]].User = -1;
        recipient.Equip[slot] = action.item;
    }
    else
    {
        if (item.User >= 0) s.Rrole[item.User].PracticeBook = -1;
        if (recipient.PracticeBook >= 0) s.Ritem[recipient.PracticeBook].User = -1;
        recipient.PracticeBook = action.item;
    }
    item.User = action.recipient;
    return {};
}
PartySkillChoices QueryPartySkill(const GameRuntime& game, PartySkill skill)
{
    PartySkillChoices result{ExplorationAvailability(game)};
    if (skill < PartySkill::Medicine || skill > PartySkill::Detox) result.availability = RejectAction("Unknown party skill");
    if (result.availability.accepted) result.members = PartyMembers(game);
    return result;
}
ActionResult EvaluatePartySkill(const GameRuntime& game, const UsePartySkillAction& action)
{
    const auto choices = QueryPartySkill(game, action.skill);
    if (!choices.availability.accepted) return choices.availability;
    auto contains = [&](int role) {
        return std::any_of(choices.members.begin(), choices.members.end(), [&](const auto& member) { return member.role == role; });
    };
    if (!contains(action.actor) || !contains(action.recipient)) return RejectAction("Choose party members as actor and recipient");
    return {};
}
ActionResult ExecutePartySkill(GameRuntime& game, const UsePartySkillAction& action)
{
    const auto evaluation = EvaluatePartySkill(game, action);
    if (!evaluation.accepted) return evaluation;
    const int amount = action.skill == PartySkill::Medicine ? EffectMedcine(game, action.actor, action.recipient)
        : EffectMedPoison(game, action.actor, action.recipient);
    return {true, amount > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
}
