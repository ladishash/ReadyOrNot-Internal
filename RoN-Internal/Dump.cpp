#include "Dump.hpp"
#include "GameData.hpp"
#include "Perf.hpp"
#include "Visual.hpp"
#include "Logger.hpp"
#include "SDK/ReadyOrNot_classes.hpp"
#include <atomic>

namespace Dump
{
    static std::atomic<bool> bRequested{ false };

    static const char* TypeName(EEntityType Type)
    {
        switch (Type)
        {
            case EEntityType::Suspect: return "Suspect";
            case EEntityType::Civilian: return "Civilian";
            case EEntityType::Ally: return "Ally";
            case EEntityType::Trap: return "Trap";
            case EEntityType::Evidence: return "Evidence";
            case EEntityType::DroppedWeapon: return "DroppedWeapon";
            case EEntityType::Reportable: return "Reportable";
            case EEntityType::Injured: return "Injured";
            default: return "Unknown";
        }
    }

    static void DumpEntity(const CachedEntity* Entity)
    {
        const SDK::FVector Pos = Entity->Actor->K2_GetActorLocation();
        Logger::Log("Entity: %s | Type: %s | Name: %s | Needs report: %d | Visible: %d | Pos: (%.0f, %.0f, %.0f)",
            Entity->Actor->GetFullName().c_str(), TypeName(Entity->Type), Entity->Name.c_str(),
            Entity->bNeedsReport, Entity->bVisible, Pos.X, Pos.Y, Pos.Z);
    }

    static void DumpBones(const CachedEntity* Entity)
    {
        auto* Mesh = static_cast<SDK::ACharacter*>(Entity->Actor)->Mesh;
        if (!Mesh) return;

        const int NumBones = Mesh->GetNumBones();
        Logger::Log("  [*] Dumping %d bones for %s:", NumBones, Entity->Actor->GetFullName().c_str());
        for (int i = 0; i < NumBones && i < 60; i++)
            Logger::Log("    [%d] %s", i, Mesh->GetBoneName(i).ToString().c_str());
    }

    static void DumpItem(SDK::ABaseItem* const* Item)
    {
        if (!*Item) return;
        const SDK::FVector Pos = (*Item)->K2_GetActorLocation();
        Logger::Log("  %s | InInventory: %d | From: %s | Evidence state: %d | Pos: (%.0f, %.0f, %.0f)",
            (*Item)->GetFullName().c_str(), (*Item)->bInInventory,
            (*Item)->PreviousOwner ? (*Item)->PreviousOwner->GetName().c_str() : "nobody",
            (*Item)->EvidenceComponent ? static_cast<int>((*Item)->EvidenceComponent->EvidenceState) : -1,
            Pos.X, Pos.Y, Pos.Z);
    }

    static void DumpReportable(SDK::AReportableActor* const* Reportable)
    {
        if (!*Reportable) return;
        const SDK::FVector Pos = (*Reportable)->K2_GetActorLocation();
        Logger::Log("  %s | Enabled: %d | Reported: %d | Pos: (%.0f, %.0f, %.0f)", (*Reportable)->GetFullName().c_str(),
            (*Reportable)->bReportableEnabled, (*Reportable)->bHasBeenReported, Pos.X, Pos.Y, Pos.Z);
    }

    // Isolates SEH so one bad object only loses its own line
    template <typename T>
    static void Try(void (*Print)(const T*), const T* Object)
    {
        __try
        {
            Print(Object);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void Request()
    {
        Logger::Log("[*] Dumping entities on the next frame...");
        bRequested = true;
    }

    void RunIfRequested()
    {
        if (!bRequested.exchange(false)) return;
        Perf::Log(Visual::IsProjectionFast());

        bool bDumpedBones = false;
        for (const CachedEntity& Entity : GameData::CachedEntities)
        {
            if (!GameData::IsAlive(Entity)) continue;
            Try(DumpEntity, &Entity);
            const bool bPerson = Entity.Type == EEntityType::Suspect || Entity.Type == EEntityType::Civilian || Entity.Type == EEntityType::Ally;
            if (bPerson && !bDumpedBones)
            {
                Try(DumpBones, &Entity);
                bDumpedBones = true;
            }
        }

        SDK::UWorld* World = SDK::UWorld::GetWorld();
        if (World && World->GameState && World->GameState->IsA(SDK::AReadyOrNotGameState::StaticClass()))
        {
            auto* GS = static_cast<SDK::AReadyOrNotGameState*>(World->GameState);
            Logger::Log("[*] AllItems.Num() = %d", GS->AllItems.Num());
            for (int i = 0; i < GS->AllItems.Num(); i++) Try<SDK::ABaseItem*>(DumpItem, &GS->AllItems[i]);

            Logger::Log("[*] AllEvidenceActors.Num() = %d", GS->AllEvidenceActors.Num());
            Logger::Log("[*] AllReportableActors.Num() = %d", GS->AllReportableActors.Num());
            for (int i = 0; i < GS->AllReportableActors.Num(); i++) Try<SDK::AReportableActor*>(DumpReportable, &GS->AllReportableActors[i]);
        }
        Logger::Log("[*] Dump Complete.");
    }
}
