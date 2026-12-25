#include "Renderer.hpp"
#include "Overlay.hpp"
#include <string>
#include <Windows.h>
#include <vector>
#include <cmath>

namespace Renderer
{
    static BoxMath::Camera CurrentCamera;

    void SetCamera(const BoxMath::Camera& Camera)
    {
        CurrentCamera = Camera;
    }

    bool GameWorldToScreen(SDK::APlayerController* PC, SDK::FVector WorldPos, SDK::FVector2D& ScreenPos)
    {
        if (!PC) return false;
        return PC->ProjectWorldLocationToScreen(WorldPos, &ScreenPos, false);
    }

    bool WorldToScreen(SDK::APlayerController* PC, SDK::FVector WorldPos, SDK::FVector2D& ScreenPos)
    {
        if (!CurrentCamera.bCalibrated) return GameWorldToScreen(PC, WorldPos, ScreenPos);
        return CurrentCamera.Project({ WorldPos.X, WorldPos.Y, WorldPos.Z }, ScreenPos.X, ScreenPos.Y);
    }

    void DrawBox(SDK::UCanvas* Canvas, SDK::FVector2D Pos, SDK::FVector2D Size, float Thickness, SDK::FLinearColor Color)
    {
        if (!Canvas) return;
        if (Overlay::IsActive())
        {
            Overlay::AddRect((float)Pos.X, (float)Pos.Y, (float)Size.X, (float)Size.Y, Thickness, Color.R, Color.G, Color.B, Color.A);
            return;
        }
        Canvas->K2_DrawBox(Pos, Size, Thickness, Color);
    }

    void DrawString(SDK::UCanvas* Canvas, const std::string& Text, SDK::FVector2D Pos, SDK::FLinearColor Color, bool bCentered)
    {
        if (!Canvas || Text.empty()) return;

        // Game text is UTF-8 here, so names in any language survive
        const int Length = MultiByteToWideChar(CP_UTF8, 0, Text.data(), (int)Text.size(), nullptr, 0);
        std::wstring Wide(Length, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, Text.data(), (int)Text.size(), Wide.data(), Length);

        if (Overlay::IsActive())
        {
            Overlay::AddText(Wide, (float)Pos.X, (float)Pos.Y, bCentered, Color.R, Color.G, Color.B, Color.A);
            return;
        }

        SDK::UEngine* Engine = SDK::UEngine::GetEngine();
        SDK::FString Str(Wide.c_str()); // Points at Wide, which has to outlive the call below
        Canvas->K2_DrawText(Engine ? Engine->MediumFont : nullptr, Str, Pos, { 1.0f, 1.0f }, Color, 1.0f, { 0,0,0,1 }, { 1,1 }, bCentered, false, true, { 0,0,0,1 });
    }

    void DrawLine(SDK::UCanvas* Canvas, SDK::FVector2D Start, SDK::FVector2D End, float Thickness, SDK::FLinearColor Color)
    {
        if (!Canvas) return;
        if (Overlay::IsActive())
        {
            Overlay::AddLine((float)Start.X, (float)Start.Y, (float)End.X, (float)End.Y, Thickness, Color.R, Color.G, Color.B, Color.A);
            return;
        }
        Canvas->K2_DrawLine(Start, End, Thickness, Color);
    }

    void DrawCircle(SDK::UCanvas* Canvas, SDK::FVector2D Center, float Radius, int Segments, float Thickness, SDK::FLinearColor Color)
    {
        if (!Canvas || Radius <= 0.0f || Segments <= 0) return;

        constexpr float TwoPi = 6.28318530718f;
        const float Step = TwoPi / static_cast<float>(Segments);

        for (int i = 0; i < Segments; ++i)
        {
            float Angle1 = static_cast<float>(i) * Step;
            float Angle2 = static_cast<float>(i + 1) * Step;

            SDK::FVector2D P1 = { Center.X + Radius * std::cos(Angle1), Center.Y + Radius * std::sin(Angle1) };
            SDK::FVector2D P2 = { Center.X + Radius * std::cos(Angle2), Center.Y + Radius * std::sin(Angle2) };

            DrawLine(Canvas, P1, P2, Thickness, Color);
        }
    }
}
