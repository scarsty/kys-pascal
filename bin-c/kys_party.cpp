#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_effects.h"
#include "kys_event.h"
#include "kys_text.h"
#include <algorithm>

namespace kysppc
{

namespace
{
std::vector<PartyMemberChoice> partyMembers(const GameView& game)
{
    std::vector<PartyMemberChoice> result;
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.teamList[slot];
        if (role >= 0 && role < game.state.roleCount)
            result.push_back({slot, role, cp950toutf8(game.state.roles[role].Name, sizeof(game.state.roles[role].Name))});
    }
    return result;
}
}
ActionResult evaluateItemUse(const GameView& game, int item)
{
    auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return availability;
    if (item < 0 || item >= game.state.itemCount || ownedItemQuantity(game, item) <= 0) return rejectAction("Item is not owned");
    return {};
}
ItemUseChoices queryItemUse(const GameView& game, int item)
{
    ItemUseChoices result;
    result.item = item;
    result.availability = evaluateItemUse(game, item);
    if (!result.availability.accepted) return result;
    const auto& s = game.state;
    const auto& record = s.items[item];
    result.type = record.ItemType;
    if (result.type < 0 || result.type > 4)
    {
        result.availability = rejectAction("Unknown item type");
        return result;
    }
    result.needsRecipient = result.type >= 1 && result.type <= 3;
    result.requiresReplacement = (result.type == 1 || result.type == 2) && record.User >= 0;
    if (result.requiresReplacement && record.User >= s.roleCount)
    {
        result.availability = rejectAction("Item has an invalid current user");
        return result;
    }
    for (const auto& member : partyMembers(game))
        if (result.needsRecipient)
        {
            auto eligibility = result.type == 3 || canEquip(game, member.role, item)
                ? ActionResult{} : rejectAction("Role does not meet item requirements");
            const int slot = record.EquipType == 1 ? 1 : 0;
            if ((result.type == 1 && s.roles[member.role].Equip[slot] >= s.itemCount) ||
                (result.type == 2 && s.roles[member.role].PracticeBook >= s.itemCount))
                eligibility = rejectAction("Role has an invalid assigned item");
            const bool transformation = eligibility.accepted && result.type != 3 && (item == 78 || item == 93) && s.roles[member.role].Sexual != 2;
            result.recipients.push_back({member, std::move(eligibility), transformation});
        }
    if (result.type == 0)
    {
        if (record.Unknown7 > 0) result.script = record.Unknown7;
        else if (s.location == 1)
        {
            constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
            if (s.sceneFacing < 0 || s.sceneFacing > 3) { result.availability = rejectAction("Invalid facing"); return result; }
            const int x = s.sceneX + dx[s.sceneFacing], y = s.sceneY + dy[s.sceneFacing];
            if (x >= 0 && x < 64 && y >= 0 && y < 64)
            {
                const int event = s.sceneTiles[s.currentScene][3][x][y];
                if (event >= 0 && event < 200 && s.sceneEvents[s.currentScene][event][3] >= 0)
                {
                    result.event = event;
                    result.script = s.sceneEvents[s.currentScene][event][3];
                }
            }
        }
        if (result.script >= static_cast<int>(game.content.scriptOffsets.size()))
            result.availability = rejectAction("Item script is unavailable");
    }
    return result;
}
ActionResult evaluateItemUse(const GameView& game, const UseItemAction& action)
{
    const auto choices = queryItemUse(game, action.item);
    if (!choices.availability.accepted) return choices.availability;
    if (!choices.needsRecipient) return {};
    const auto recipient = std::find_if(choices.recipients.begin(), choices.recipients.end(),
        [&](const auto& entry) { return entry.member.role == action.recipient; });
    if (recipient == choices.recipients.end()) return rejectAction("Choose a party member as recipient");
    if (!recipient->eligibility.accepted) return recipient->eligibility;
    if (choices.requiresReplacement && !action.replaceExisting) return rejectAction("Confirm replacing the item's current user");
    if (recipient->requiresTransformation && !action.acceptTransformation) return rejectAction("Confirm the required character transformation");
    return {};
}
ActionResult executeItemUse(GameRuntime& game, const UseItemAction& action)
{
    auto evaluation = evaluateItemUse(game, action);
    if (!evaluation.accepted) return evaluation;
    const auto choices = queryItemUse(game, action.item);
    auto& s = game.state;
    auto& item = s.items[action.item];
    s.currentItem = action.item;
    if (choices.type == 0)
    {
        if (choices.script >= 0)
        {
            if (choices.event >= 0) { s.currentEvent = choices.event; s.cameraX = s.sceneX; s.cameraY = s.sceneY; }
            pushScriptFrame(game, choices.script);
            s.scriptContinuation.frames.back().returnEvent = -1;
            s.scriptContinuation.frames.back().checkSceneTransition = true;
        }
        return {};
    }
    if (choices.type == 4) return {true, ActionStatus::NoEffect, "Hidden weapons require battle"};
    auto& recipient = s.roles[action.recipient];
    if (choices.type == 3)
    {
        const auto before = recipient;
        eatOneItem(game, action.recipient, action.item);
        instruct_32(game, action.item, -1);
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, action.recipient, recipient, 1,
            cp950toutf8(item.Name, sizeof(item.Name)), before});
        return {};
    }
    if ((action.item == 78 || action.item == 93) && recipient.Sexual != 2) recipient.Sexual = 2;
    if (choices.type == 1)
    {
        const int slot = item.EquipType >= 0 && item.EquipType <= 1 ? item.EquipType : 0;
        if (item.User >= 0) s.roles[item.User].Equip[slot] = -1;
        if (recipient.Equip[slot] >= 0) s.items[recipient.Equip[slot]].User = -1;
        recipient.Equip[slot] = action.item;
    }
    else
    {
        if (item.User >= 0) s.roles[item.User].PracticeBook = -1;
        if (recipient.PracticeBook >= 0) s.items[recipient.PracticeBook].User = -1;
        recipient.PracticeBook = action.item;
    }
    item.User = action.recipient;
    return {};
}
PartySkillChoices queryPartySkill(const GameView& game, PartySkill skill)
{
    PartySkillChoices result{evaluateExplorationAction(game)};
    if (skill < PartySkill::Medicine || skill > PartySkill::Detox) result.availability = rejectAction("Unknown party skill");
    if (result.availability.accepted) result.members = partyMembers(game);
    return result;
}
ActionResult evaluatePartySkill(const GameView& game, const UsePartySkillAction& action)
{
    const auto choices = queryPartySkill(game, action.skill);
    if (!choices.availability.accepted) return choices.availability;
    auto contains = [&](int role) {
        return std::any_of(choices.members.begin(), choices.members.end(), [&](const auto& member) { return member.role == role; });
    };
    if (!contains(action.actor) || !contains(action.recipient)) return rejectAction("Choose party members as actor and recipient");
    return {};
}
ActionResult executePartySkill(GameRuntime& game, const UsePartySkillAction& action)
{
    const auto evaluation = evaluatePartySkill(game, action);
    if (!evaluation.accepted) return evaluation;
    const int amount = action.skill == PartySkill::Medicine ? effectMedcine(game, action.actor, action.recipient)
        : effectMedPoison(game, action.actor, action.recipient);
    return {true, amount > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
}

} // namespace kysppc
