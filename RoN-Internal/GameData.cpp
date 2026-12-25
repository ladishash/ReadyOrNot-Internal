#include "GameData.hpp"
#include "Config.hpp"
#include "Names.hpp"
#include "SDK/ReadyOrNot_classes.hpp"
#include <excpt.h>

std::vector<CachedEntity> GameData::CachedEntities;
std::mutex GameData::DataMutex;

static bool IsCollected(const SDK::UEvidenceComponent* Evidence)
{
    return Evidence && (Evidence->EvidenceState == SDK::EEvidenceActorState::Collected ||
                        Evidence->EvidenceState == SDK::EEvidenceActorState::Extraction);
}

// The name comes from the game, so new weapons and items work without a list here.
// Falls back to the class name if the item has no display name.
static std::string DisplayName(const SDK::AActor* Actor, const SDK::FText& Text)
{
    std::string Name = Text.TextData ? Names::Trim(Text.ToString()) : "";
    return Name.empty() ? Names::FromClassName(Actor->Class->GetName()) : Name;
}

// Fills in type and status for a character. Returns false if it shouldn't be listed.
static bool ClassifyCharacter(SDK::AReadyOrNotCharacter* Character, CachedEntity& Entity)
{
    // Native base classes, so every suspect/civilian/SWAT blueprint matches
    if (Character->IsA(SDK::ASuspectCharacter::StaticClass())) {
        Entity.Type = EEntityType::Suspect;
    }
    else if (Character->IsA(SDK::ACivilianCharacter::StaticClass())) {
        Entity.Type = EEntityType::Civilian;
    }
    else if (Character->IsA(SDK::ASWATCharacter::StaticClass())) {
        Entity.Type = EEntityType::Ally;
    }
    else {
        return false;
    }

    SDK::FVector Loc = Character->K2_GetActorLocation();
    // Filter camera entities specifically near 0,0,-1000, allowing valid underground entities
    if (Loc.Z > -1050.0f && Loc.Z < -950.0f &&
        Loc.X > -50.0f && Loc.X < 50.0f &&
        Loc.Y > -50.0f && Loc.Y < 50.0f)
    {
        return false;
    }

    if (Character->IsDeadOrUnconscious()) {
        Entity.Status = EEntityStatus::Dead;
    }
    else if (Character->IsArrested()) {
        Entity.Status = EEntityStatus::Arrested;
    }
    else if (Entity.Type == EEntityType::Suspect && Character->IsSurrendered()) {
        Entity.Status = EEntityStatus::Surrendered;
    }

    Entity.bNeedsReport = Entity.Type != EEntityType::Ally &&
                          (Entity.Status == EEntityStatus::Dead || Entity.Status == EEntityStatus::Arrested) &&
                          !Character->bHasBeenReported;
    if (Entity.bNeedsReport)
    {
        Entity.Name = Entity.Status == EEntityStatus::Dead ? "Report: downed " : "Report: arrested ";
        Entity.Name += Entity.Type == EEntityType::Suspect ? "suspect" : "civilian";
    }
    else if (Entity.Type == EEntityType::Suspect && Entity.Status == EEntityStatus::Active)
    {
        Entity.Name = "Suspect";
    }
    else if (Entity.Status == EEntityStatus::Surrendered)
    {
        Entity.Name = "Arrest: surrendered suspect";
    }
    return true;
}

static bool ClassifyInjured(const SDK::AIncapacitatedHuman* Human, CachedEntity& Entity)
{
    // Groups may get reported through one of them
    const auto* Leader = Human->MasterHumanInGroup;
    if (Human->bHasBeenReported || (Leader && Leader->bHasBeenReported)) return false;

    Entity.Type = EEntityType::Injured;
    Entity.Status = Human->bIsDead ? EEntityStatus::Dead : EEntityStatus::Active;
    Entity.bNeedsReport = true;
    Entity.Name = Human->bIsDead ? "Report: dead " : "Report: injured ";
    Entity.Name += Human->Team == SDK::ETeamType::TT_SUSPECT ? "suspect" : "civilian";
    return true;
}

// The game's own trap name, or what kind of trap it is if that's empty
static std::string TrapDisplayName(const SDK::ATrapActor* Trap)
{
    std::string Name = Names::Trim(Trap->TrapName.ToString());
    if (Name.empty())
    {
        switch (Trap->TrapType)
        {
            case SDK::ETrapType::Alarm: Name = "Alarm trap"; break;
            case SDK::ETrapType::Flashbang: Name = "Flashbang trap"; break;
            case SDK::ETrapType::Explosive: Name = "Explosive trap"; break;
            case SDK::ETrapType::ToxicGas: Name = "Gas trap"; break;
            default: Name = Names::FromClassName(Trap->Class->GetName()); break;
        }
    }

    if (Trap->TrapStatus == SDK::ETrapState::TS_Activated) Name += " (triggered)";
    if (Trap->TrapStatus == SDK::ETrapState::TS_Disabled) Name += " (disarmed)";
    return Name;
}

static bool ClassifyActor(SDK::AActor* Actor, CachedEntity& Entity)
{
    Entity.Actor = Actor;

    if (Actor->IsA(SDK::ATrapActor::StaticClass()))
    {
        auto* Trap = static_cast<SDK::ATrapActor*>(Actor);
        Entity.Type = EEntityType::Trap;
        Entity.Status = Trap->TrapStatus == SDK::ETrapState::TS_Live ? EEntityStatus::TrapLive : EEntityStatus::TrapDisabled;
        Entity.Name = TrapDisplayName(Trap);
        return true;
    }

    // AEvidenceActor (It is not the suspect's dropped weapon.)
    if (Actor->IsA(SDK::AEvidenceActor::StaticClass()))
    {
        auto* Evidence = static_cast<SDK::AEvidenceActor*>(Actor);
        if (IsCollected(Evidence->EvidenceComponent)) return false;
        Entity.Type = EEntityType::Evidence;
        Entity.Name = DisplayName(Actor, Evidence->EvidenceName);
        return true;
    }

    if (Actor->IsA(SDK::AIncapacitatedHuman::StaticClass()))
        return ClassifyInjured(static_cast<SDK::AIncapacitatedHuman*>(Actor), Entity);

    if (Actor->IsA(SDK::AReadyOrNotCharacter::StaticClass()))
        return ClassifyCharacter(static_cast<SDK::AReadyOrNotCharacter*>(Actor), Entity);

    return false;
}

// Loose items that came from a suspect, plus loose guns with no recorded owner
static bool ClassifyItem(SDK::ABaseItem* Item, CachedEntity& Entity)
{
    if (Item->bInInventory || IsCollected(Item->EvidenceComponent)) return false;

    const bool bGun = Item->IsA(SDK::ABaseWeapon::StaticClass());
    if (Item->PreviousOwner)
    {
        if (!Item->PreviousOwner->IsA(SDK::ASuspectCharacter::StaticClass())) return false;
    }
    else if (!bGun || !Item->EvidenceComponent)
    {
        return false;
    }

    Entity.Actor = Item;
    Entity.Type = EEntityType::DroppedWeapon;
    Entity.bIsGun = bGun;
    Entity.Name = DisplayName(Item, Item->ItemName);
    return true;
}

static bool ClassifyReportable(SDK::AReportableActor* Reportable, CachedEntity& Entity)
{
    if (!Reportable->bReportableEnabled || Reportable->bHasBeenReported) return false;

    Entity.Actor = Reportable;
    Entity.Type = EEntityType::Reportable;
    Entity.bNeedsReport = true;
    Entity.Name = DisplayName(Reportable, Reportable->ReportableName);
    return true;
}

// Isolates SEH so one bad object is skipped instead of losing the whole list
template <typename T>
static bool Try(bool (*Classify)(T*, CachedEntity&), T* Object, CachedEntity& Entity)
{
    __try
    {
        return Classify(Object, Entity);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void CheckVisible(SDK::APlayerController* PC, const SDK::FVector& Camera, CachedEntity& Entity)
{
    __try
    {
        Entity.bVisible = PC->LineOfSightTo(Entity.Actor, Camera, false);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Entity.bVisible = true;
    }
}

template <typename T>
static void Collect(SDK::TArray<T*>& Objects, bool (*Classify)(T*, CachedEntity&), const void* Skip, std::vector<CachedEntity>& Out)
{
    for (int i = 0; i < Objects.Num(); i++)
    {
        T* Object = Objects[i];
        if (!Object || Object == Skip) continue;

        CachedEntity Entity;
        if (Try(Classify, Object, Entity)) Out.push_back(std::move(Entity));
    }
}

void GameData::Update(SDK::UWorld* World)
{
    if (!World || !World->PersistentLevel) return;

    std::vector<CachedEntity> LocalBuffer;

    SDK::APlayerController* PC = nullptr;
    if (World->OwningGameInstance && World->OwningGameInstance->LocalPlayers.Num() > 0 && World->OwningGameInstance->LocalPlayers[0])
        PC = World->OwningGameInstance->LocalPlayers[0]->PlayerController;

    // Iterate ALL levels (PersistentLevel + streaming sub-levels)
    // Evidence, weapons, etc. are often in sub-levels, not PersistentLevel
    for (int i = 0; i < World->Levels.Num(); i++)
    {
        if (SDK::ULevel* Level = World->Levels[i])
            Collect(Level->Actors, ClassifyActor, PC ? PC->Pawn : nullptr, LocalBuffer);
    }

    // GameState-based detection: Dropped weapons & Reportable actors
    if (World->GameState && World->GameState->IsA(SDK::AReadyOrNotGameState::StaticClass()))
    {
        auto* GS = static_cast<SDK::AReadyOrNotGameState*>(World->GameState);
        Collect(GS->AllItems, ClassifyItem, nullptr, LocalBuffer);
        Collect(GS->AllReportableActors, ClassifyReportable, nullptr, LocalBuffer);
    }

    const auto& Visual = Config::Get().Visual;
    if (Visual.bEnabled && Visual.bWallColors && PC && PC->PlayerCameraManager)
    {
        const SDK::FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
        for (CachedEntity& Entity : LocalBuffer) CheckVisible(PC, Camera, Entity);
    }

    std::lock_guard<std::mutex> Lock(DataMutex);
    CachedEntities = std::move(LocalBuffer);
}

void GameData::Clear()
{
    std::lock_guard<std::mutex> Lock(DataMutex);
    CachedEntities.clear();
}
