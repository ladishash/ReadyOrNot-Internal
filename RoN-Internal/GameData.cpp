#include "GameData.hpp"
#include "Names.hpp"
#include "SDK/ReadyOrNot_classes.hpp"
#include <excpt.h>
#include <algorithm>
#include <unordered_map>

std::vector<CachedEntity> GameData::CachedEntities;
std::mutex GameData::DataMutex;

// Actors we care about, with their place in the game's object list
static std::unordered_map<SDK::AActor*, int> Known;

// Where ScanSome continues
static int ScanLevel = 0;
static int ScanActor = 0;
static bool bScannedOnce = false;

static bool IsAlive(const SDK::AActor* Actor, int Index)
{
    return SDK::UObject::GObjects->GetByIndex(Index) == Actor;
}

bool GameData::IsAlive(const CachedEntity& Entity)
{
    return Entity.Actor && ::IsAlive(Entity.Actor, Entity.Index);
}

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

template <typename T>
static void Collect(SDK::TArray<T*>& Objects, bool (*Classify)(T*, CachedEntity&), const void* Skip, std::vector<CachedEntity>& Out)
{
    for (int i = 0; i < Objects.Num(); i++)
    {
        T* Object = Objects[i];
        if (!Object || Object == Skip) continue;

        CachedEntity Entity;
        if (!Try(Classify, Object, Entity)) continue;
        Entity.Index = Object->Index;
        Out.push_back(std::move(Entity));
    }
}

static bool IsInteresting(const SDK::AActor* Actor)
{
    return Actor->IsA(SDK::AReadyOrNotCharacter::StaticClass()) || Actor->IsA(SDK::AEvidenceActor::StaticClass()) ||
           Actor->IsA(SDK::ATrapActor::StaticClass()) || Actor->IsA(SDK::AIncapacitatedHuman::StaticClass());
}

void GameData::ScanSome(SDK::UWorld* World)
{
    // A level has tens of thousands of actors, so only the first pass goes fast
    int Budget = bScannedOnce ? 1000 : 10000;

    // Levels includes streaming sub-levels. Evidence, weapons, etc. are often in those.
    while (Budget > 0)
    {
        if (ScanLevel >= World->Levels.Num())
        {
            ScanLevel = 0;
            ScanActor = 0;
            bScannedOnce = true;
            return;
        }

        SDK::ULevel* Level = World->Levels[ScanLevel];
        if (!Level || ScanActor >= Level->Actors.Num())
        {
            ScanLevel++;
            ScanActor = 0;
            Budget--;
            continue;
        }

        SDK::AActor* Actor = Level->Actors[ScanActor++];
        Budget--;
        if (Actor && IsInteresting(Actor)) Known[Actor] = Actor->Index;
    }
}

// On some maps an injured person has an invisible reportable object on top of them, and that is what
// gets reported. The person's own reported flag never changes then.
static SDK::AReportableActor* FindReportMarker(SDK::AActor* Human, SDK::TArray<SDK::AReportableActor*>& Reportables)
{
    const SDK::FVector Position = Human->K2_GetActorLocation();
    SDK::AReportableActor* Closest = nullptr;
    double ClosestDistance = 100.0;
    for (int i = 0; i < Reportables.Num(); i++)
    {
        SDK::AReportableActor* Reportable = Reportables[i];
        if (!Reportable) continue;

        const double Distance = Position.GetDistanceTo(Reportable->K2_GetActorLocation());
        if (Distance >= ClosestDistance) continue;

        // Something else to report can lie next to them, so go by the name unless it's right on top
        if (Distance > 50.0 && Reportable->Class->GetName().find("Incapacitated") == std::string::npos) continue;
        Closest = Reportable;
        ClosestDistance = Distance;
    }
    return Closest;
}

static void LinkReportMarkers(SDK::TArray<SDK::AReportableActor*>& Reportables, std::vector<CachedEntity>& Entities)
{
    std::vector<const SDK::AActor*> Remove;
    for (const CachedEntity& Entity : Entities)
    {
        if (Entity.Type != EEntityType::Injured) continue;

        const SDK::AReportableActor* Marker = FindReportMarker(Entity.Actor, Reportables);
        if (!Marker) continue;
        if (Marker->bHasBeenReported) Remove.push_back(Entity.Actor); // Done
        else if (Marker->bReportableEnabled) Remove.push_back(Marker); // Same thing twice, keep the person
    }
    std::erase_if(Entities, [&](const CachedEntity& Entity) {
        return std::find(Remove.begin(), Remove.end(), Entity.Actor) != Remove.end();
    });
}

void GameData::Update(SDK::UWorld* World)
{
    if (!World || !World->PersistentLevel) return;

    std::vector<CachedEntity> LocalBuffer;

    SDK::APawn* MyPawn = nullptr;
    if (World->OwningGameInstance && World->OwningGameInstance->LocalPlayers.Num() > 0 && World->OwningGameInstance->LocalPlayers[0])
    {
        if (auto* PC = World->OwningGameInstance->LocalPlayers[0]->PlayerController) MyPawn = PC->Pawn;
    }

    for (auto It = Known.begin(); It != Known.end();)
    {
        SDK::AActor* Actor = It->first;
        if (!::IsAlive(Actor, It->second) || Actor->bActorIsBeingDestroyed)
        {
            It = Known.erase(It);
            continue;
        }
        ++It;
        if (Actor == MyPawn) continue;

        CachedEntity Entity;
        if (!Try(ClassifyActor, Actor, Entity)) continue;
        Entity.Index = Actor->Index;
        LocalBuffer.push_back(std::move(Entity));
    }

    // GameState-based detection: Dropped weapons & Reportable actors
    if (World->GameState && World->GameState->IsA(SDK::AReadyOrNotGameState::StaticClass()))
    {
        auto* GS = static_cast<SDK::AReadyOrNotGameState*>(World->GameState);
        Collect(GS->AllItems, ClassifyItem, nullptr, LocalBuffer);
        Collect(GS->AllReportableActors, ClassifyReportable, nullptr, LocalBuffer);
        LinkReportMarkers(GS->AllReportableActors, LocalBuffer);
    }

    // Keep what we know about walls, Visual.cpp refreshes that a few entities at a time
    std::unordered_map<const SDK::AActor*, const CachedEntity*> Previous;
    for (const CachedEntity& Entity : CachedEntities) Previous[Entity.Actor] = &Entity;
    for (CachedEntity& Entity : LocalBuffer)
    {
        auto Old = Previous.find(Entity.Actor);
        if (Old == Previous.end()) continue;
        Entity.bVisible = Old->second->bVisible;
        Entity.VisibleCheckedAt = Old->second->VisibleCheckedAt;
    }

    std::lock_guard<std::mutex> Lock(DataMutex);
    CachedEntities = std::move(LocalBuffer);
}

void GameData::Clear()
{
    std::lock_guard<std::mutex> Lock(DataMutex);
    CachedEntities.clear();
    Known.clear();
    ScanLevel = 0;
    ScanActor = 0;
    bScannedOnce = false;
}
