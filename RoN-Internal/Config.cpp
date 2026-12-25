#include "Config.hpp"
#include <filesystem>
#include <shlwapi.h>
#include <cstdio>
#include <cmath>
#include <cstdlib>

#pragma comment(lib, "Shlwapi.lib")

namespace Config
{
    Settings InternalSettings;

    Settings& Get()
    {
        return InternalSettings;
    }

    std::string GetConfigPath()
    {
        char Path[MAX_PATH];
        HMODULE hModule = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&Get, &hModule);
        GetModuleFileNameA(hModule, Path, MAX_PATH);

        std::filesystem::path DllPath(Path);
        return DllPath.replace_extension(".ini").string();
    }

    // Helpers
    void WriteColor(const char* Section, const char* Key, Color& C, const std::string& Path) {
        char Buf[64];
        sprintf_s(Buf, "%.2f,%.2f,%.2f,%.2f", C.R, C.G, C.B, C.A);
        WritePrivateProfileStringA(Section, Key, Buf, Path.c_str());
    }

    static std::vector<std::string> Warnings;

    static void Warn(const char* Section, const char* Key, const std::string& Text) {
        Warnings.push_back(std::string("[") + Section + "] " + Key + "=" + Text + " isn't valid, using the default");
    }

    static std::string ReadText(const char* Section, const char* Key, const std::string& Path) {
        char Buf[128];
        GetPrivateProfileStringA(Section, Key, "", Buf, sizeof(Buf), Path.c_str());
        return Buf;
    }

    // True if only blanks or a "; comment" follow the value
    static bool IsEndOfValue(const char* Rest) {
        while (*Rest == ' ' || *Rest == '\t') Rest++;
        return *Rest == '\0' || *Rest == ';';
    }

    static float ReadFloat(const char* Section, const char* Key, float Default, float Min, float Max, const std::string& Path) {
        const std::string Text = ReadText(Section, Key, Path);
        if (Text.empty()) return Default;

        char* End = nullptr;
        const float Value = std::strtof(Text.c_str(), &End);
        if (End == Text.c_str() || !IsEndOfValue(End) || !std::isfinite(Value) || Value < Min || Value > Max) {
            Warn(Section, Key, Text);
            return Default;
        }
        return Value;
    }

    static int ReadInt(const char* Section, const char* Key, int Default, int Min, int Max, const std::string& Path) {
        const std::string Text = ReadText(Section, Key, Path);
        if (Text.empty()) return Default;

        char* End = nullptr;
        const long Value = std::strtol(Text.c_str(), &End, 10);
        if (End == Text.c_str() || !IsEndOfValue(End) || Value < Min || Value > Max) {
            Warn(Section, Key, Text);
            return Default;
        }
        return static_cast<int>(Value);
    }

    static bool ReadBool(const char* Section, const char* Key, bool Default, const std::string& Path) {
        return ReadInt(Section, Key, Default, 0, 1, Path) != 0;
    }

    static int ReadKey(const char* Section, const char* Key, int Default, const std::string& Path) {
        return ReadInt(Section, Key, Default, 1, 254, Path);
    }

    Color ReadColor(const char* Section, const char* Key, Color Default, const std::string& Path) {
        const std::string Text = ReadText(Section, Key, Path);
        if (Text.empty()) return Default;

        Color C = Default;
        const int Found = sscanf_s(Text.c_str(), "%f,%f,%f,%f", &C.R, &C.G, &C.B, &C.A);
        if (Found < 3 || !std::isfinite(C.R) || !std::isfinite(C.G) || !std::isfinite(C.B) || !std::isfinite(C.A)) {
            Warn(Section, Key, Text);
            return Default;
        }
        return C;
    }

    std::vector<std::string> Load()
    {
        Warnings.clear();
        std::string Path = GetConfigPath();

        // Visual
        InternalSettings.Visual.bEnabled = ReadBool("Visual", "Enabled", true, Path);
        InternalSettings.Visual.bBox = ReadBool("Visual", "Box", false, Path);
        InternalSettings.Visual.bBoxSuspectOnly = ReadBool("Visual", "BoxSuspectOnly", false, Path);
        InternalSettings.Visual.bSkeleton = ReadBool("Visual", "Skeleton", true, Path);
        InternalSettings.Visual.bSkeletonHeadCircle = ReadBool("Visual", "SkeletonHeadCircle", true, Path);
        InternalSettings.Visual.bSkeletonDead = ReadBool("Visual", "SkeletonDead", false, Path);
        InternalSettings.Visual.bSkeletonDeadSuspect = ReadBool("Visual", "SkeletonDeadSuspect", true, Path);
        InternalSettings.Visual.bNameTags = ReadBool("Visual", "NameTags", true, Path);
        InternalSettings.Visual.bTraps = ReadBool("Visual", "Traps", true, Path);
        InternalSettings.Visual.bEvidence = ReadBool("Visual", "Evidence", true, Path);
        InternalSettings.Visual.bDroppedWeapon = ReadBool("Visual", "DroppedWeapon", true, Path);
        InternalSettings.Visual.bReportable = ReadBool("Visual", "Reportable", true, Path);

        InternalSettings.Visual.BoxThickness = ReadFloat("Visual", "BoxThickness", 2.0f, 0.1f, 50.0f, Path);

        InternalSettings.Visual.SkeletonThickness = ReadFloat("Visual", "SkeletonThickness", 1.0f, 0.1f, 50.0f, Path);

        InternalSettings.Visual.bCounter = ReadBool("Visual", "Counter", true, Path);
        InternalSettings.Visual.bWallColors = ReadBool("Visual", "WallColors", true, Path);
        InternalSettings.Visual.HiddenBrightness = ReadFloat("Visual", "HiddenBrightness", 0.35f, 0.0f, 1.0f, Path);

        // Colors
        InternalSettings.Visual.ColSuspect = ReadColor("Visual", "ColorSuspect", { 1.0f, 0.0f, 0.0f, 1.0f }, Path);
        InternalSettings.Visual.ColCivilian = ReadColor("Visual", "ColorCivilian", { 0.0f, 1.0f, 0.0f, 1.0f }, Path);
        InternalSettings.Visual.ColAlly = ReadColor("Visual", "ColorAlly", { 0.0f, 0.5f, 1.0f, 1.0f }, Path);
        InternalSettings.Visual.ColSurrendered = ReadColor("Visual", "ColorSurrendered", { 1.0f, 1.0f, 1.0f, 1.0f }, Path);
        InternalSettings.Visual.ColArrested = ReadColor("Visual", "ColorArrested", { 1.0f, 0.5f, 0.0f, 1.0f }, Path);
        InternalSettings.Visual.ColTrap = ReadColor("Visual", "ColorTrap", { 1.0f, 0.0f, 1.0f, 1.0f }, Path); // Default Purple
        InternalSettings.Visual.ColEvidence = ReadColor("Visual", "ColorEvidence", { 0.0f, 1.0f, 1.0f, 1.0f }, Path); // Default Cyan
        InternalSettings.Visual.ColDroppedWeapon = ReadColor("Visual", "ColorDroppedWeapon", { 1.0f, 1.0f, 0.0f, 1.0f }, Path); // Default Yellow
        InternalSettings.Visual.ColReportable = ReadColor("Visual", "ColorReportable", { 1.0f, 0.5f, 1.0f, 1.0f }, Path); // Default Pink

        // Debug
        InternalSettings.Debug.bConsoleEnabled = ReadBool("Debug", "ConsoleEnabled", true, Path);
        InternalSettings.Debug.bVerboseLog = ReadBool("Debug", "VerboseLog", false, Path);
        InternalSettings.Debug.bSkipSdkCheck = ReadBool("Debug", "SkipSdkCheck", false, Path);

        // Keys
        InternalSettings.Keys.ToggleVisual = ReadKey("Keys", "ToggleVisual", VK_F1, Path);
        InternalSettings.Keys.ToggleSkeleton = ReadKey("Keys", "ToggleSkeleton", VK_F2, Path);
        InternalSettings.Keys.ToggleBoxSuspectOnly = ReadKey("Keys", "ToggleBoxSuspectOnly", VK_F3, Path);
        InternalSettings.Keys.ReloadConfig = ReadKey("Keys", "ReloadConfig", VK_F5, Path);
        InternalSettings.Keys.ToggleCounter = ReadKey("Keys", "ToggleCounter", VK_F4, Path);
        InternalSettings.Keys.ToggleBoxes = ReadKey("Keys", "ToggleBoxes", VK_F7, Path);
        InternalSettings.Keys.SyncMore = ReadKey("Keys", "SyncMore", VK_PRIOR, Path);
        InternalSettings.Keys.SyncLess = ReadKey("Keys", "SyncLess", VK_NEXT, Path);
        InternalSettings.Keys.ToggleOfficial = ReadKey("Keys", "ToggleOfficial", VK_F6, Path);
        InternalSettings.Keys.Detach = ReadKey("Keys", "Detach", VK_END, Path);
        InternalSettings.Keys.DumpEntities = ReadKey("Keys", "DumpEntities", VK_F9, Path);

        // Misc
        InternalSettings.Misc.bForceOfficial = ReadBool("Misc", "ForceOfficial", false, Path);

        // Overlay
        InternalSettings.Overlay.bEnabled = ReadBool("Overlay", "Enabled", false, Path);
        InternalSettings.Overlay.bHideFromCapture = ReadBool("Overlay", "HideFromCapture", true, Path);
        InternalSettings.Overlay.SyncFrames = ReadFloat("Overlay", "SyncFrames", 1.5f, 0.0f, 5.0f, Path);

        return Warnings;
    }

    static void SaveSync(const std::string& Path) {
        char Buf[16];
        sprintf_s(Buf, "%.2f", InternalSettings.Overlay.SyncFrames);
        WritePrivateProfileStringA("Overlay", "SyncFrames", Buf, Path.c_str());
    }

    void AdjustSync(float Step)
    {
        float& Sync = InternalSettings.Overlay.SyncFrames;
        Sync += Step;
        if (Sync < 0.0f) Sync = 0.0f;
        if (Sync > 5.0f) Sync = 5.0f;
        SaveSync(GetConfigPath());
    }

    void Save()
    {
        std::string Path = GetConfigPath();

        // Visual
        WritePrivateProfileStringA("Visual", "Enabled", InternalSettings.Visual.bEnabled ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "Box", InternalSettings.Visual.bBox ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "BoxSuspectOnly", InternalSettings.Visual.bBoxSuspectOnly ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "Skeleton", InternalSettings.Visual.bSkeleton ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "SkeletonHeadCircle", InternalSettings.Visual.bSkeletonHeadCircle ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "SkeletonDead", InternalSettings.Visual.bSkeletonDead ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "SkeletonDeadSuspect", InternalSettings.Visual.bSkeletonDeadSuspect ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "NameTags", InternalSettings.Visual.bNameTags ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "Traps", InternalSettings.Visual.bTraps ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "Evidence", InternalSettings.Visual.bEvidence ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "DroppedWeapon", InternalSettings.Visual.bDroppedWeapon ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "Reportable", InternalSettings.Visual.bReportable ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "BoxThickness", std::to_string(InternalSettings.Visual.BoxThickness).c_str(), Path.c_str());
        WritePrivateProfileStringA("Visual", "SkeletonThickness", std::to_string(InternalSettings.Visual.SkeletonThickness).c_str(), Path.c_str());

        WritePrivateProfileStringA("Visual", "Counter", InternalSettings.Visual.bCounter ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "WallColors", InternalSettings.Visual.bWallColors ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Visual", "HiddenBrightness", std::to_string(InternalSettings.Visual.HiddenBrightness).c_str(), Path.c_str());

        // Colors
        WriteColor("Visual", "ColorSuspect", InternalSettings.Visual.ColSuspect, Path);
        WriteColor("Visual", "ColorCivilian", InternalSettings.Visual.ColCivilian, Path);
        WriteColor("Visual", "ColorAlly", InternalSettings.Visual.ColAlly, Path);
        WriteColor("Visual", "ColorSurrendered", InternalSettings.Visual.ColSurrendered, Path);
        WriteColor("Visual", "ColorArrested", InternalSettings.Visual.ColArrested, Path);
        WriteColor("Visual", "ColorTrap", InternalSettings.Visual.ColTrap, Path);
        WriteColor("Visual", "ColorEvidence", InternalSettings.Visual.ColEvidence, Path);
        WriteColor("Visual", "ColorDroppedWeapon", InternalSettings.Visual.ColDroppedWeapon, Path);
        WriteColor("Visual", "ColorReportable", InternalSettings.Visual.ColReportable, Path);

        // Debug
        WritePrivateProfileStringA("Debug", "ConsoleEnabled", InternalSettings.Debug.bConsoleEnabled ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Debug", "VerboseLog", InternalSettings.Debug.bVerboseLog ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Debug", "SkipSdkCheck", InternalSettings.Debug.bSkipSdkCheck ? "1" : "0", Path.c_str());

        // Keys
        WritePrivateProfileStringA("Keys", "ToggleVisual", std::to_string(InternalSettings.Keys.ToggleVisual).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ToggleSkeleton", std::to_string(InternalSettings.Keys.ToggleSkeleton).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ToggleBoxSuspectOnly", std::to_string(InternalSettings.Keys.ToggleBoxSuspectOnly).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ReloadConfig", std::to_string(InternalSettings.Keys.ReloadConfig).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ToggleCounter", std::to_string(InternalSettings.Keys.ToggleCounter).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ToggleBoxes", std::to_string(InternalSettings.Keys.ToggleBoxes).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "SyncMore", std::to_string(InternalSettings.Keys.SyncMore).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "SyncLess", std::to_string(InternalSettings.Keys.SyncLess).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "ToggleOfficial", std::to_string(InternalSettings.Keys.ToggleOfficial).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "Detach", std::to_string(InternalSettings.Keys.Detach).c_str(), Path.c_str());
        WritePrivateProfileStringA("Keys", "DumpEntities", std::to_string(InternalSettings.Keys.DumpEntities).c_str(), Path.c_str());

        // Misc
        WritePrivateProfileStringA("Misc", "ForceOfficial", InternalSettings.Misc.bForceOfficial ? "1" : "0", Path.c_str());

        // Overlay
        WritePrivateProfileStringA("Overlay", "Enabled", InternalSettings.Overlay.bEnabled ? "1" : "0", Path.c_str());
        WritePrivateProfileStringA("Overlay", "HideFromCapture", InternalSettings.Overlay.bHideFromCapture ? "1" : "0", Path.c_str());
        SaveSync(Path);
    }
}
