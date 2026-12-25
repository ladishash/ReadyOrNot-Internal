#pragma once
#include "SDK/Engine_classes.hpp"

namespace Visual
{
    void Draw(SDK::UCanvas* Canvas);

    // Forgets everything tied to the old level. Game thread only.
    void OnLevelChange();

    // False if our own screen math didn't match the game's, so the slow way is used
    bool IsProjectionFast();
}
