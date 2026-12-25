#include <Windows.h>
#include <vector>
#include <string>
#include <chrono>

#include "SDK/Engine_classes.hpp"
#include "SDK/ReadyOrNot_classes.hpp"
#include "Hooks.hpp"
#include "GameData.hpp"
#include "Logger.hpp"
#include "Config.hpp"
#include "OfficialScore.hpp"
#include "Overlay.hpp"
#include "Dump.hpp"
#include "SdkCheck.hpp"

// The console belongs to our process too, so it has to be ruled out
static bool IsGameInFront() {
    HWND Front = GetForegroundWindow();
    DWORD Pid = 0;
    GetWindowThreadProcessId(Front, &Pid);
    return Pid == GetCurrentProcessId() && Front != GetConsoleWindow();
}

// Held down now, or tapped since we last asked. Without the second part, a quick tap
// between two checks would be lost.
static bool WasPressed(int Key) {
    return (GetAsyncKeyState(Key) & 0x8001) != 0;
}

bool IsKeyPressed(int Key) {
    return WasPressed(Key) && IsGameInFront();
}

// Unloading also works from our own console window
static bool IsDetachPressed() {
    if (!WasPressed(Config::Get().Keys.Detach)) return false;
    const HWND Console = GetConsoleWindow();
    return IsGameInFront() || (Console && GetForegroundWindow() == Console);
}

std::string KeyToString(int vk) {
    char buffer[64];
    UINT scanCode = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    LONG lParam = (scanCode << 16);

    switch (vk) {
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
        case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT:
        case VK_UP: case VK_DOWN: case VK_DIVIDE: case VK_RMENU: case VK_RCONTROL:
            lParam |= (1 << 24);
            break;
    }

    if (GetKeyNameTextA(lParam, buffer, sizeof(buffer)) > 0)
        return std::string(buffer);

    return std::to_string(vk);
}

// Helper function to isolate SEH usage
void SafeLoopBody()
{
    __try 
    {
        SDK::UEngine* Engine = SDK::UEngine::GetEngine();
        SDK::UWorld* World = SDK::UWorld::GetWorld();

        if (!Engine || (uintptr_t)Engine < 0x10000) return;
        if (!World || (uintptr_t)World < 0x10000) return;

        OfficialScore::Update(World);

        auto GI = World->OwningGameInstance;
        auto LP = (GI && GI->LocalPlayers.Num() > 0) ? GI->LocalPlayers[0] : nullptr;
        auto MyController = LP ? LP->PlayerController : nullptr;
        if (MyController) Hooks::Ensure(MyController->MyHUD);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        // Just a silent catch
    }
}

static void LogConfigWarnings(const std::vector<std::string>& Warnings)
{
    for (const std::string& Warning : Warnings) Logger::Log("[!] Setting %s", Warning.c_str());
}

// Returns true once the SDK is confirmed to fit this game. Otherwise explains why not.
static bool IsSdkRight()
{
    if (Config::Get().Debug.bSkipSdkCheck)
    {
        Logger::Log("[!] SDK check skipped (SkipSdkCheck=1)");
        return true;
    }

    Logger::Log("[*] Checking that the SDK matches this game...");
    std::vector<std::string> Problems;
    SdkCheck::Result Result = SdkCheck::Run(Problems);

    // Injected while the game is still loading: give it some time
    const ULONGLONG Deadline = GetTickCount64() + 20000;
    while (Result == SdkCheck::Result::NotReady && GetTickCount64() < Deadline && !IsDetachPressed())
    {
        Sleep(500);
        Result = SdkCheck::Run(Problems);
    }

    if (Result == SdkCheck::Result::Match)
    {
        Logger::Log("[+] SDK matches this game");
        return true;
    }

    Logger::Init(); // Show this even if the console is turned off
    Logger::Log("[!] THIS SDK DOESN'T MATCH YOUR GAME. Nothing was hooked.");
    for (size_t i = 0; i < Problems.size() && i < 10; i++) Logger::Log("    - %s", Problems[i].c_str());
    if (Problems.size() > 10) Logger::Log("    - and %d more", static_cast<int>(Problems.size() - 10));
    if (Result == SdkCheck::Result::NotReady)
        Logger::Log("[!] If the game was still loading, press %s and inject again from the main menu.", KeyToString(Config::Get().Keys.Detach).c_str());
    Logger::Log("[!] Otherwise, make a new SDK from this version of the game and rebuild.");
    Logger::Log("[!] To run anyway, set SkipSdkCheck=1 under [Debug] in the ini.");
    return false;
}

DWORD MainThread(HMODULE Module)
{
    // Forget keys pressed before we were injected, or the End that unloaded the last copy could unload this one too
    for (int Key = 1; Key < 255; Key++) WasPressed(Key);

    Logger::StartNewFile();
    const std::vector<std::string> ConfigWarnings = Config::Load();

    if (Config::Get().Debug.bConsoleEnabled)
    {
        Logger::Init();
    }

    Logger::Log("[+] Ready or Not Internal Loaded");
    Logger::Log("[+] Config Loaded from: %s", Config::GetConfigPath().c_str());
    LogConfigWarnings(ConfigWarnings);
    Logger::Log("[+] Press %s to TOGGLE Visual", KeyToString(Config::Get().Keys.ToggleVisual).c_str());
    Logger::Log("[+] Press %s to TOGGLE Skeleton Visual", KeyToString(Config::Get().Keys.ToggleSkeleton).c_str());
    Logger::Log("[+] Press %s to TOGGLE Box Suspect-Only", KeyToString(Config::Get().Keys.ToggleBoxSuspectOnly).c_str());
    Logger::Log("[+] Press %s to TOGGLE What's Left Counter", KeyToString(Config::Get().Keys.ToggleCounter).c_str());
    Logger::Log("[+] Press %s to TOGGLE Boxes (names, skeletons and trap outlines stay)", KeyToString(Config::Get().Keys.ToggleBoxes).c_str());
    Logger::Log("[+] Press %s / %s to SYNC the boxes with the picture (later / earlier)", KeyToString(Config::Get().Keys.SyncMore).c_str(), KeyToString(Config::Get().Keys.SyncLess).c_str());
    Logger::Log("[+] Press %s to TOGGLE Official Patch", KeyToString(Config::Get().Keys.ToggleOfficial).c_str());
    Logger::Log("[+] Press %s to RELOAD Config", KeyToString(Config::Get().Keys.ReloadConfig).c_str());
    Logger::Log("[+] Press %s to DETACH/UNLOAD", KeyToString(Config::Get().Keys.Detach).c_str());

    const bool bSdkRight = IsSdkRight();
    if (bSdkRight) Overlay::Apply();

    bool bRunning = true;
    
    bool bVisualTogglePressed = false;
    bool bSkeletonTogglePressed = false;
    bool bBoxSuspectTogglePressed = false;
    bool bOfficialTogglePressed = false;
    bool bCounterTogglePressed = false;
    bool bSyncPressed = false;
    bool bBoxesTogglePressed = false;

    while (bRunning)
    {
        if (IsDetachPressed()) {
            Logger::Log("[!] Detach Key Pressed. Unloading...");
            bRunning = false;
            break;
        }

        if (!bSdkRight)
        {
            Sleep(50); // Nothing works without the right SDK, so just wait to be unloaded
            continue;
        }

        if (IsKeyPressed(Config::Get().Keys.ReloadConfig)) {
            LogConfigWarnings(Config::Load());
            Overlay::Apply();
            Logger::Log("[*] Config Reloaded!");
            Sleep(500); 
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleVisual)) {
            if (!bVisualTogglePressed) {
                Config::Get().Visual.bEnabled = !Config::Get().Visual.bEnabled;
                Logger::Log("[*] Visual Toggled: %s", Config::Get().Visual.bEnabled ? "ON" : "OFF");
                bVisualTogglePressed = true;
            }
        } else {
            bVisualTogglePressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleSkeleton)) {
            if (!bSkeletonTogglePressed) {
                Config::Get().Visual.bSkeleton = !Config::Get().Visual.bSkeleton;
                Logger::Log("[*] Skeleton Visual Toggled: %s", Config::Get().Visual.bSkeleton ? "ON" : "OFF");
                bSkeletonTogglePressed = true;
            }
        } else {
            bSkeletonTogglePressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleBoxSuspectOnly)) {
            if (!bBoxSuspectTogglePressed) {
                Config::Get().Visual.bBoxSuspectOnly = !Config::Get().Visual.bBoxSuspectOnly;
                Logger::Log("[*] Box Suspect Only Toggled: %s", Config::Get().Visual.bBoxSuspectOnly ? "ON" : "OFF");
                bBoxSuspectTogglePressed = true;
            }
        } else {
            bBoxSuspectTogglePressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleCounter)) {
            if (!bCounterTogglePressed) {
                Config::Get().Visual.bCounter = !Config::Get().Visual.bCounter;
                Logger::Log("[*] What's Left Counter Toggled: %s", Config::Get().Visual.bCounter ? "ON" : "OFF");
                bCounterTogglePressed = true;
            }
        } else {
            bCounterTogglePressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleBoxes)) {
            if (!bBoxesTogglePressed) {
                Config::Get().Visual.bBox = !Config::Get().Visual.bBox;
                Logger::Log("[*] Boxes Toggled: %s", Config::Get().Visual.bBox ? "ON" : "OFF");
                bBoxesTogglePressed = true;
            }
        } else {
            bBoxesTogglePressed = false;
        }

        const bool bSyncMore = IsKeyPressed(Config::Get().Keys.SyncMore);
        const bool bSyncLess = IsKeyPressed(Config::Get().Keys.SyncLess);
        if (bSyncMore || bSyncLess) {
            if (!bSyncPressed) {
                Config::AdjustSync(bSyncMore ? 0.25f : -0.25f);
                Overlay::Apply();
                Overlay::ShowSync();
                Logger::Log("[*] Box Sync: %.2f frames", Config::Get().Overlay.SyncFrames);
            }
            bSyncPressed = true;
        } else {
            bSyncPressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.ToggleOfficial)) {
            if (!bOfficialTogglePressed) {
                Config::Get().Misc.bForceOfficial = !Config::Get().Misc.bForceOfficial;
                Logger::Log("[*] Force Official Score: %s", Config::Get().Misc.bForceOfficial ? "ON" : "OFF");
                bOfficialTogglePressed = true;
            }
        } else {
            bOfficialTogglePressed = false;
        }

        if (IsKeyPressed(Config::Get().Keys.DumpEntities)) {
            Dump::Request();
            Sleep(500);
        }

        SafeLoopBody();

        Sleep(50); 
    }

    Config::Get().Visual.bEnabled = false;
    Sleep(150); // One more frame, so Visual can give the game its animation settings back

    const bool bSafeToUnload = Hooks::Shutdown();
    Overlay::Stop();
    if (!bSafeToUnload)
    {
        // Unloading now would crash the game, and an unhooked DLL does no harm
        Logger::Log("[!] The game is still using the DLL, so it stays loaded but turned off. Restart the game to inject again.");
        return 0;
    }
    Logger::Cleanup();
    FreeLibraryAndExitThread(Module, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        CreateThread(0, 0, (LPTHREAD_START_ROUTINE)MainThread, hModule, 0, 0);
        break;
    }

    return TRUE;
}