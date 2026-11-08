#include "kys_game_impl.h"
#include "kys_backend.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_operations.h"
#include "kys_text.h"
#include <algorithm>

namespace kysppc
{

namespace
{
std::vector<PartyMemberChoice> partyMembers(const ExplorationView& game)
{
    std::vector<PartyMemberChoice> result;
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.campaign.teamList[slot];
        if (role >= 0 && role < game.state.campaign.roleCount)
            result.push_back({slot, role, cp950toutf8(game.state.campaign.roles[role].Name, sizeof(game.state.campaign.roles[role].Name))});
    }
    return result;
}
}
ActionResult evaluateItemUse(const ExplorationView& game, int item)
{
    auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return availability;
    if (item < 0 || item >= game.state.campaign.itemCount || game.campaign.itemQuantity(item) <= 0) return rejectAction("Item is not owned");
    return {};
}
ItemUseChoices queryItemUse(const ExplorationView& game, int item)
{
    ItemUseChoices result;
    result.item = item;
    result.availability = evaluateItemUse(game, item);
    if (!result.availability.accepted) return result;
    const auto& s = game.state;
    const auto& record = game.state.campaign.items[item];
    result.type = record.ItemType;
    if (result.type < 0 || result.type > 4)
    {
        result.availability = rejectAction("Unknown item type");
        return result;
    }
    result.needsRecipient = result.type >= 1 && result.type <= 3;
    result.requiresReplacement = (result.type == 1 || result.type == 2) && record.User >= 0;
    if (result.requiresReplacement && record.User >= game.state.campaign.roleCount)
    {
        result.availability = rejectAction("Item has an invalid current user");
        return result;
    }
    for (const auto& member : partyMembers(game))
        if (result.needsRecipient)
        {
            auto eligibility = result.type == 3 || game.campaign.canEquip(member.role, item)
                ? ActionResult{} : rejectAction("Role does not meet item requirements");
            const int slot = record.EquipType == 1 ? 1 : 0;
            if ((result.type == 1 && game.state.campaign.roles[member.role].Equip[slot] >= game.state.campaign.itemCount) ||
                (result.type == 2 && game.state.campaign.roles[member.role].PracticeBook >= game.state.campaign.itemCount))
                eligibility = rejectAction("Role has an invalid assigned item");
            const bool transformation = eligibility.accepted && result.type != 3 && (item == 78 || item == 93) && game.state.campaign.roles[member.role].Sexual != 2;
            result.recipients.push_back({member, std::move(eligibility), transformation});
        }
    if (result.type == 0)
    {
        if (record.Unknown7 > 0) result.script = record.Unknown7;
        else if (game.state.control.location == 1)
        {
            constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
            if (game.state.exploration.sceneFacing < 0 || game.state.exploration.sceneFacing > 3) { result.availability = rejectAction("Invalid facing"); return result; }
            const int x = game.state.exploration.sceneX + dx[game.state.exploration.sceneFacing], y = game.state.exploration.sceneY + dy[game.state.exploration.sceneFacing];
            if (x >= 0 && x < 64 && y >= 0 && y < 64)
            {
                const int event = game.state.campaign.sceneTiles[game.state.exploration.currentScene][3][x][y];
                if (event >= 0 && event < 200 && game.state.campaign.sceneEvents[game.state.exploration.currentScene][event][3] >= 0)
                {
                    result.event = event;
                    result.script = game.state.campaign.sceneEvents[game.state.exploration.currentScene][event][3];
                }
            }
        }
        if (result.script >= static_cast<int>(game.content.scriptOffsets.size()))
            result.availability = rejectAction("Item script is unavailable");
    }
    return result;
}
ActionResult evaluateItemUse(const ExplorationView& game, const UseItemAction& action)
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
ActionResult Game::useItem(const UseItemAction& action)
{
    auto& runtime = *runtime_;
    auto evaluation = evaluateItemUse(runtime, action);
    if (!evaluation.accepted) return evaluation;
    const auto choices = queryItemUse(runtime, action.item);
    auto& item = runtime.state.campaign.items[action.item];
    runtime.control.currentItem = action.item;
    if (choices.type == 0)
    {
        if (choices.script >= 0)
        {
            if (choices.event >= 0) { runtime.control.currentEvent = choices.event; runtime.exploration.setCamera(runtime.state.exploration.sceneX, runtime.state.exploration.sceneY); }
            invokeScript({choices.script, -1, true});

        }
        return {};
    }
    if (choices.type == 4) return {true, ActionStatus::NoEffect, "Hidden weapons require battle"};
    auto& recipient = runtime.state.campaign.roles[action.recipient];
    if (choices.type == 3)
    {
        const auto before = recipient;
        runtime.campaign.applyItem(action.recipient, action.item);
        runtime.campaign.changeItemQuantity(action.item, -1);
        runtime.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, action.recipient, recipient, 1,
            cp950toutf8(item.Name, sizeof(item.Name)), before});
        return {};
    }
    return runtime.campaign.equip(action);
}
PartySkillChoices queryPartySkill(const ExplorationView& game, PartySkill skill)
{
    PartySkillChoices result{evaluateExplorationAction(game)};
    if (skill < PartySkill::Medicine || skill > PartySkill::Detox) result.availability = rejectAction("Unknown party skill");
    if (result.availability.accepted) result.members = partyMembers(game);
    return result;
}
ActionResult evaluatePartySkill(const ExplorationView& game, const UsePartySkillAction& action)
{
    const auto choices = queryPartySkill(game, action.skill);
    if (!choices.availability.accepted) return choices.availability;
    auto contains = [&](int role) {
        return std::any_of(choices.members.begin(), choices.members.end(), [&](const auto& member) { return member.role == role; });
    };
    if (!contains(action.actor) || !contains(action.recipient)) return rejectAction("Choose party members as actor and recipient");
    return {};
}
ActionResult Campaign::usePartySkill(const UsePartySkillAction& action)
{
    if (action.skill < PartySkill::Medicine || action.skill > PartySkill::Detox) return rejectAction("Unknown party skill");
    if (action.actor < 0 || action.actor >= state_->roleCount || action.recipient < 0 || action.recipient >= state_->roleCount ||
        !isPartyMember(action.actor) || !isPartyMember(action.recipient)) return rejectAction("Choose party members as actor and recipient");
    const int amount = action.skill == PartySkill::Medicine ? healPartyMember(action.actor, action.recipient)
        : detoxPartyMember(action.actor, action.recipient);
    return {true, amount > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
}

} // namespace kysppc
