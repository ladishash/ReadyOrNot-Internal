#pragma once
#include "SDK/Engine_classes.hpp"
#include <string>
#include "BoxMath.hpp"

// Windows GDI Macro cleanup
#ifdef DrawText
#undef DrawText
#endif

namespace Renderer
{
    // Used by WorldToScreen from now on, if it is calibrated. Set it every frame.
    void SetCamera(const BoxMath::Camera& Camera);

    // Asks the game. Slow, so use WorldToScreen for anything that happens often.
    bool GameWorldToScreen(SDK::APlayerController* PC, SDK::FVector WorldPos, SDK::FVector2D& ScreenPos);

    bool WorldToScreen(SDK::APlayerController* PC, SDK::FVector WorldPos, SDK::FVector2D& ScreenPos);
    void DrawBox(SDK::UCanvas* Canvas, SDK::FVector2D TopLeft, SDK::FVector2D Size, float Thickness, SDK::FLinearColor Color);
    void DrawString(SDK::UCanvas* Canvas, const std::string& Text, SDK::FVector2D Pos, SDK::FLinearColor Color, bool bCentered = true);
    void DrawLine(SDK::UCanvas* Canvas, SDK::FVector2D Start, SDK::FVector2D End, float Thickness, SDK::FLinearColor Color);
    void DrawCircle(SDK::UCanvas* Canvas, SDK::FVector2D Center, float Radius, int Segments, float Thickness, SDK::FLinearColor Color);
}