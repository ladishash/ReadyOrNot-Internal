#pragma once
#include "SDK/Engine_classes.hpp"

namespace Visual
{
    void Draw(SDK::UCanvas* Canvas);

    // Forgets everything tied to the old level. Game thread only.
    void OnLevelChange();
}
