#pragma once
#include <vector>
#include <mutex>
#include <string>
#include "SDK/Engine_classes.hpp"

enum class EEntityType {
    Unknown,
    Suspect,
    Civilian,
    Ally,
    Trap,
    Evidence,
    DroppedWeapon,
    Reportable,
    Injured     // Hurt or dead person placed in the level. The game doesn't count them as characters.
};

enum class EEntityStatus {
    Active,     // Default state
    Surrendered, // Suspect who gave up but isn't cuffed yet
    Arrested,   // Hands cuffed
    Dead,       // Dead or Unconscious
    TrapLive,   // Live Trap
    TrapDisabled // Disarmed/Exploded
};

struct CachedEntity {
    SDK::AActor* Actor = nullptr;
    int Index = -1;             // Place in the game's object list, to tell if the actor still exists
    EEntityType Type = EEntityType::Unknown;
    EEntityStatus Status = EEntityStatus::Active;
    std::string Name;           // Label under the box: the game's name for items and traps, or what to report
    bool bIsGun = false;        // DroppedWeapon: an actual weapon, not a loose magazine etc.
    bool bNeedsReport = false;  // Dead or arrested, but not reported to TOC yet
    bool bVisible = true;       // False when something solid is in the way
    double VisibleCheckedAt = 0; // Perf::NowMs() of the last check
};

class GameData {
public:
    // Written on the game thread only. Other threads must hold DataMutex to read it.
    static std::vector<CachedEntity> CachedEntities;
    static std::mutex DataMutex;

    // Looks through a small part of the level for new entities. Call every frame, on the game thread.
    static void ScanSome(SDK::UWorld* World);

    // Updates the state of everything found so far. Must be called from the game thread (see Hooks.cpp).
    static void Update(SDK::UWorld* World);

    // False once the game has thrown the actor away, so its memory must not be touched
    static bool IsAlive(const CachedEntity& Entity);

    // Clears the cache safely. Game thread only.
    static void Clear();
};
