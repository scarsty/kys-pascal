#pragma once

#include <array>
#include <chrono>
#include "kys_presentation_events.h"

#include "kys_continuation.h"
#include "kys_actions.h"
#include "kys_game.h"

namespace kysppc
{
struct GameView;
struct RuleExecution;
class Campaign;
class GameplayRandom;
class Exploration;
class BattleSystem;
// Instruction lengths in int16 words, shared by execution and inspection.
inline constexpr std::array eventWidths = { 1, 4, 3, 14, 4, 3, 5, 1, 2, 3, 2, 3, 1, 1, 1, 1, 4, 6, 4, 3, 3, 2, 1, 3, 1, 5, 6, 4, 6, 6, 5, 4, 3, 4, 3, 5, 4, 2, 5, 2, 2, 4, 3, 4, 7, 3, 3, 3, 3, 3, 8, 1, 1, 1, 1, 5, 2, 1, 1, 1, 6, 3, 7, 3, 1, 1, 2, 2 };

struct GameContent;
class ScriptMemoryView;
struct ScriptInvocation
{
    int script = -1;
    std::optional<int> returnEvent;
    bool checkSceneTransition = false;
};
struct ScriptBattleRequest
{
    int battle = 0, getexp = 0;
    bool returnToScript = false;
    int winJump = 0, lossJump = 0;
};
struct ScriptReturned
{
    std::optional<int> returnEvent;
    bool checkSceneTransition = false;
};
using ScriptControl = std::variant<std::monostate, ScriptBattleRequest, ScriptReturned>;
struct ScriptAdvanceResult { bool advanced = false; ScriptControl control; };
struct ScriptData
{
    int16_t x50[0x8000]{};
    ScriptContinuation scriptContinuation;
};
struct ScriptTransfer
{
    std::optional<int> location;
    std::optional<ScriptInvocation> invocation;
};

class ScriptMachine
{
public:
    explicit ScriptMachine(const GameContent& content);
    ~ScriptMachine();
    const ScriptData& view() const { return *data_; }
    ScriptTransfer takeTransfer() { return std::exchange(transfer_, {}); }
    void invoke(ScriptInvocation request);
    void instruct_0();
    void instruct_1(int talknum, int headnum, int dismode);
    void instruct_2(int inum, int amount);
    void instruct_3(std::vector<int> list);
    void instruct_8(int musicnum);
    void instruct_10(int rnum);
    void instruct_12();
    void instruct_13();
    void instruct_14();
    void instruct_15();
    void instruct_17(std::vector<int> list);
    int instruct_18(int inum, int jump1, int jump2);
    void instruct_19(int x, int y);
    void instruct_21(int rnum);
    void instruct_22();
    void instruct_23(int rnum, int poison);
    void instruct_25(int x1, int y1, int x2, int y2);
    void instruct_26(int snum, int en, int add1, int add2, int add3);
    void instruct_27(int en, int beginpic, int endpic);
    int instruct_29(int rnum, int r1, int r2, int jump1, int jump2);
    void instruct_30(int x1, int y1, int x2, int y2);
    int instruct_31(int moneynum, int jump1, int jump2);
    void instruct_32(int inum, int amount);
    void instruct_33(int rnum, int magicnum, int dismode);
    void instruct_34(int rnum, int iq);
    void instruct_35(int rnum, int magiclistnum, int magicnum, int exp);
    void instruct_37(int ethics);
    void instruct_38(int snum, int layernum, int oldpic, int newpic);
    void instruct_39(int snum);
    void instruct_40(int director);
    void instruct_41(int rnum, int inum, int amount);
    int instruct_43(int inum, int jump1, int jump2);
    void instruct_44(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
    void instruct_44e(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3);
    void instruct_45(int rnum, int speed);
    void instruct_46(int rnum, int mp);
    void instruct_47(int rnum, int attack);
    void instruct_48(int rnum, int hp);
    void instruct_49(int rnum, int mpProportion);
    int instruct_50(std::vector<int> list);
    void instruct_51();
    void instruct_52();
    void instruct_53();
    void instruct_54();
    void instruct_56(int repute);
    void instruct_57();
    void instruct_59();
    void instruct_62(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
    void endAmi();
    void instruct_63(int rnum, int sexual);
    void instruct_66(int musicnum);
    void instruct_67(int soundNumber);
    int instruct_50e(int code, int e1, int e2, int e3, int e4, int e5, int e6);
    void studyMagic(int rnum, int magicnum, int newmagicnum, int level, int dismode);
    void newTalk(int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content = "", const std::string& disname = "");

    ScriptAdvanceResult advance();
    void resumeBattle(size_t depth, bool victory, int winJump, int lossJump);
    void setBattleActor(int actor);
    ActionResult validate(const AnswerScriptChoice& reply) const;
    ActionResult answer(const AnswerScriptChoice& reply);
    ActionResult validate(const AnswerScriptNumber& reply) const;
    ActionResult answer(const AnswerScriptNumber& reply);
    ActionResult validate(const AnswerScriptKey& reply) const;
    ActionResult answer(const AnswerScriptKey& reply);
    ActionResult validate(const AnswerScriptText& reply) const;
    ActionResult answer(const AnswerScriptText& reply);
    ActionResult validate(const AnswerScriptAim& reply) const;
    ActionResult answer(const AnswerScriptAim& reply);
private:
    std::unique_ptr<GameView> view_;
    const GameView& inputs() const { return *view_; }
    RuleExecution policy() const;
    void bind(GameView view, Campaign& campaign, GameplayRandom& random,
        std::vector<PresentationEvent>& events, Exploration& exploration, BattleSystem& battle,
        std::chrono::steady_clock::time_point clock);
    Campaign* campaign_ = nullptr;
    GameplayRandom* random_ = nullptr;
    std::vector<PresentationEvent>* events_ = nullptr;
    Exploration* exploration_ = nullptr;
    BattleSystem* battle_ = nullptr;
    std::chrono::steady_clock::time_point clockOrigin_;
    ScriptTransfer transfer_;
    const GameContent& content_;
    std::unique_ptr<ScriptData> data_;
    ScriptAdvanceResult advanceTournament(ScriptFrame& frame);
    void beginScriptShop();
    ScriptReturned finishScriptFrame();
    bool yieldExtendedScriptInput(const std::vector<int>& args);
    friend class Game;
    friend struct GameFixtureAccess;
    friend class ScriptMemoryView;
};
bool validScriptAimTarget(const GameView& game, const ScriptAimDecision& decision, int x, int y);

} // namespace kysppc
