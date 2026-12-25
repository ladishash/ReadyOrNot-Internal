#pragma once
#include "SDK/Engine_classes.hpp"

namespace Hooks
{
    bool Ensure(SDK::AHUD* TargetHUD); // Hooks this HUD, or does nothing if it already is
    bool Shutdown(); // Unhooks and waits for the game to leave our code. False if it never did.
    void Reset();
}
