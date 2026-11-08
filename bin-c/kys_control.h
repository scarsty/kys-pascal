#pragma once
#include "kys_continuation.h"
namespace kysppc
{
struct GameControlData
{
    int currentEvent = -1;
    int currentItem = -1;
    int location = 0;
    std::optional<CharacterCreationContinuation> characterCreation;
    bool campaignStarted = false;
};

}
