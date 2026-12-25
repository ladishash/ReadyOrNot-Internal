#pragma once
#include <string>
#include <vector>
#include <Windows.h>

namespace Config
{
    struct Color {
        float R, G, B, A;
    };

    struct VisualSettings {
        bool bEnabled = true;
        bool bBox = false;
        bool bBoxSuspectOnly = false;       // When true, 2D box only renders for Suspects (enemy AI)
        bool bSkeleton = true;
        bool bSkeletonHeadCircle = true;
        bool bSkeletonDead = false;
        bool bSkeletonDeadSuspect = true;   // Dead suspects always show skeleton (unreported bodies)
        bool bNameTags = true;
        bool bTraps = true;
        bool bEvidence = true;
        bool bDroppedWeapon = true;
        bool bReportable = true;
        float BoxThickness = 1.0f;
        float SkeletonThickness = 1.0f;
        bool bCounter = true;               // "What's left" list in the corner, works with outlines off too
        bool bWallColors = true;            // Darker color when something solid is in the way
        float HiddenBrightness = 0.35f;

        Color ColSuspect = { 1.0f, 0.0f, 0.0f, 1.0f };
        Color ColCivilian = { 0.0f, 1.0f, 0.0f, 1.0f };
        Color ColAlly = { 0.0f, 0.5f, 1.0f, 1.0f };
        Color ColSurrendered = { 1.0f, 1.0f, 1.0f, 1.0f };
        Color ColArrested = { 1.0f, 0.5f, 0.0f, 1.0f };
        Color ColTrap = { 1.0f, 0.0f, 1.0f, 1.0f };
        Color ColEvidence = { 0.0f, 1.0f, 1.0f, 1.0f };
        Color ColDroppedWeapon = { 1.0f, 1.0f, 0.0f, 1.0f };
        Color ColReportable = { 1.0f, 0.5f, 1.0f, 1.0f };
    };

    struct DebugSettings {
        bool bConsoleEnabled = true;
        bool bVerboseLog = false; 
        bool bSkipSdkCheck = false;     // Run even if the SDK looks wrong for this game
    };

    struct Keybinds {
        int ToggleVisual = VK_F1;
        int ToggleSkeleton = VK_F2;
        int ToggleBoxSuspectOnly = VK_F3;
        int ReloadConfig = VK_F5;
        int ToggleCounter = VK_F4;
        int ToggleBoxes = VK_F7;
        int SyncMore = VK_PRIOR;        // Page Up
        int SyncLess = VK_NEXT;         // Page Down
        int ToggleOfficial = VK_F6;
        int Detach = VK_END;            // Not F11: the game and most windows use that for fullscreen
        int DumpEntities = VK_F9;
    };

    struct MiscSettings {
        bool bForceOfficial = false;
    };

    struct OverlaySettings {
        bool bEnabled = false;          // Draw in a separate window instead of on the game's HUD
        bool bHideFromCapture = true;   // Leave that window out of screen recordings
        float SyncFrames = 1.5f;        // How many game frames to hold the shapes, so they line up with the picture
    };

    struct Settings {
        VisualSettings Visual;
        DebugSettings Debug;
        Keybinds Keys;
        MiscSettings Misc;
        OverlaySettings Overlay;
    };

    // Accessor
    Settings& Get();
    std::string GetConfigPath();

    // File Operations
    // Settings that can't be read keep their default. Returns a message for each one.
    std::vector<std::string> Load();
    void Save();

    // Changes the box sync, keeps it in range and remembers it in the ini
    void AdjustSync(float Step);
}
