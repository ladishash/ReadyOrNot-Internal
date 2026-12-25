#include "Hooks.hpp"
#include "Visual.hpp"
#include "GameData.hpp"
#include "Overlay.hpp"
#include "Dump.hpp"
#include "Perf.hpp"
#include <atomic>
#include "SDK/Engine_classes.hpp"
#include "SDK/Basic.hpp"
#include <Windows.h>
#include "Logger.hpp"

void** AHUD_VTable = nullptr;
using ProcessEvent_t = void(*)(SDK::UObject*, SDK::UFunction*, void*);
ProcessEvent_t oProcessEvent = nullptr;
bool bIsHooked = false;
static int DrawHUDName = 0; // Name number of ReceiveDrawHUD

// How many calls are inside hkProcessEvent right now, so we know when it's safe to unload
static std::atomic<int> CallsInHook{ 0 };
struct HookCallCounter {
    HookCallCounter() { CallsInHook++; }
    ~HookCallCounter() { CallsInHook--; }
};

// Looks for new entities a bit every frame, and refreshes the ones we know every 100 ms. Runs on the game thread because
// it calls game functions on NPCs, which aren't safe to call from our own thread.
void SafeUpdateEntities()
{
    static ULONGLONG LastUpdate = 0;
    static SDK::ULevel* LastLevel = nullptr;

    __try
    {
        SDK::UWorld* World = SDK::UWorld::GetWorld();
        if (!World) return;

        if (World->PersistentLevel != LastLevel)
        {
            // Everything we remember belongs to the old level
            LastLevel = World->PersistentLevel;
            LastUpdate = 0;
            GameData::Clear();
            Visual::OnLevelChange();
        }

        GameData::ScanSome(World);

        const ULONGLONG Now = GetTickCount64();
        if (Now - LastUpdate < 100) return;
        LastUpdate = Now;

        GameData::Update(World);
        Dump::RunIfRequested();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        // Keep the previous list and try again next time
    }
}

// function to isolate SEH
void SafeDrawHUD(SDK::AHUD* HUD)
{
    __try
    {
        if (HUD && HUD->Canvas)
        {
            Visual::Draw(HUD->Canvas);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        // means we're skipping this frame 
    }
}

void hkProcessEvent(SDK::UObject* Caller, SDK::UFunction* Function, void* Parms)
{
    const HookCallCounter Counter;

    if (Caller && Function)
    {
        // Check for DrawHUD event. Comparing the name's number is much cheaper than its text.
        if (Function->Name.ComparisonIndex == DrawHUDName)
        {
            if (oProcessEvent)
                oProcessEvent(Caller, Function, Parms);

            if (Caller->IsA(SDK::AHUD::StaticClass()))
            {
                const double Start = Perf::NowMs();
                SafeUpdateEntities();
                const double Scanned = Perf::NowMs();
                Overlay::BeginFrame();
                SafeDrawHUD(static_cast<SDK::AHUD*>(Caller));
                Overlay::EndFrame();
                Perf::AddFrame(Scanned - Start, Perf::NowMs() - Scanned);
            }
            return;
        }
    }

    if (oProcessEvent)
        oProcessEvent(Caller, Function, Parms);
}

// True if the address belongs to the game's exe, where its real function tables live
static bool IsInGameExe(const void* Address)
{
    HMODULE Module = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
               static_cast<LPCSTR>(Address), &Module) && Module == GetModuleHandleA(nullptr);
}

// The function table is shared by every HUD of the same class and outlives them all, so a new
// level's HUD is already hooked. We only need to act when a different kind of HUD shows up.
bool Hooks::Ensure(SDK::AHUD* TargetHUD)
{
    if (!TargetHUD) return false;

    void** VTable = *reinterpret_cast<void***>(TargetHUD);
    if (bIsHooked && VTable == AHUD_VTable) return true;

    // Only touch a HUD the game still lists as alive, not one that is being destroyed
    if (!IsInGameExe(VTable) || SDK::UObject::GObjects->GetByIndex(TargetHUD->Index) != TargetHUD ||
        !TargetHUD->IsA(SDK::AHUD::StaticClass())) return false;
    if (bIsHooked) Hooks::Reset();

    SDK::UFunction* DrawHUD = SDK::AHUD::StaticClass()->GetFunction("HUD", "ReceiveDrawHUD");
    if (!DrawHUD) return false;
    DrawHUDName = DrawHUD->Name.ComparisonIndex;

    AHUD_VTable = VTable;
    int Index = SDK::Offsets::ProcessEventIdx;

    oProcessEvent = (ProcessEvent_t)VTable[Index];

    Logger::Log("[+] Found Active HUD: %s", TargetHUD->GetName().c_str());
    Logger::Log("[+] VTable: %p | Idx: %d", VTable, Index);

    // Then we Hook by swapping the pointer in VTable
    DWORD OldProtection;
    if (VirtualProtect(&VTable[Index], sizeof(void*), PAGE_EXECUTE_READWRITE, &OldProtection))
    {
        VTable[Index] = (void*)hkProcessEvent;
        VirtualProtect(&VTable[Index], sizeof(void*), OldProtection, &OldProtection);
        Logger::Log("[+] Hooked ProcessEvent on Active HUD successfully!");
        bIsHooked = true;
        return true;
    }
    
    Logger::Log("[!] Failed to change VTable protection");
    return false;
}

void Hooks::Reset()
{
    // IMPORTANT: We must restore the VTable because VTables are shared across instances.
    // If it's not restored, the new HUD will use our hook, but our `oProcessEvent` will be null, causing a crash or other undefined behavior
    if (bIsHooked && AHUD_VTable && oProcessEvent)
    {
        int Index = SDK::Offsets::ProcessEventIdx;
        DWORD OldProtection;
        if (VirtualProtect(&AHUD_VTable[Index], sizeof(void*), PAGE_EXECUTE_READWRITE, &OldProtection))
        {
            AHUD_VTable[Index] = (void*)oProcessEvent;
            VirtualProtect(&AHUD_VTable[Index], sizeof(void*), OldProtection, &OldProtection);
            Logger::Log("[-] VTable Restored during Reset.");
        }
    }

    // Clear state
    bIsHooked = false;
    AHUD_VTable = nullptr;
    // oProcessEvent stays set: the game thread may still be inside our hook
    Logger::Log("[*] Hooks Reset");
}

bool Hooks::Shutdown()
{
    Hooks::Reset();

    // The game may have picked up our address just before we removed it, so give it time to arrive
    Sleep(100);
    for (int i = 0; i < 300 && CallsInHook > 0; i++) Sleep(10);
    if (CallsInHook > 0) return false;

    Sleep(50); // Counted out, but may still be on its last few instructions
    return true;
}
