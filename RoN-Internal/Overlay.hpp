#pragma once
#include <string>

// Optional transparent window that draws the outlines on top of the game instead of
// on the game's own HUD. Windows can leave it out of recordings (HideFromCapture).
namespace Overlay
{
    // Starts or stops the overlay to match the current config
    void Apply();

    // Closes the window and waits for its thread. Must run before the DLL unloads.
    void Stop();

    // True once the window is up and ready to draw
    bool IsActive();

    // Game thread: shapes added between these two calls are shown together
    void BeginFrame();
    void EndFrame();

    // Shows the current sync setting in the corner for two seconds
    void ShowSync();

    void AddLine(float X1, float Y1, float X2, float Y2, float Thickness, float R, float G, float B, float A);
    void AddText(const std::wstring& Text, float X, float Y, bool bCentered, float R, float G, float B, float A);
    void AddRect(float X, float Y, float Width, float Height, float Thickness, float R, float G, float B, float A);
}
