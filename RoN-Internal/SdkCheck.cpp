#include "SdkCheck.hpp"
#include "SDK/Engine_classes.hpp"
#include "SDK/ReadyOrNot_classes.hpp"
#include <Windows.h>
#include <cstddef>

namespace SdkCheck
{
    struct Field { const char* Class; const char* Name; SDK::UClass* (*GetClass)(); size_t Offset; };
    struct Function { const char* Class; const char* Name; SDK::UClass* (*GetClass)(); };

    #define FIELD(Class, Name) { #Class, #Name, &SDK::Class::StaticClass, offsetof(SDK::Class, Name) }
    #define FUNCTION(Class, UnrealClass, Name) { UnrealClass, #Name, &SDK::Class::StaticClass }

    // Every field the code reads, except ToggleOfficial's. When you use a new one, add it here.
    static const Field Fields[] = {
        FIELD(UWorld, PersistentLevel), FIELD(UWorld, Levels), FIELD(UWorld, OwningGameInstance), FIELD(UWorld, GameState),
        FIELD(UGameInstance, LocalPlayers), FIELD(UPlayer, PlayerController), FIELD(UEngine, GameViewport), FIELD(UEngine, MediumFont),
        FIELD(UGameViewportClient, World), FIELD(APlayerController, MyHUD), FIELD(APlayerController, PlayerCameraManager),
        FIELD(AController, Pawn), FIELD(AHUD, Canvas), FIELD(ACharacter, Mesh),
        FIELD(USkeletalMeshComponent, SkeletalMeshAsset), FIELD(USkinnedMeshComponent, VisibilityBasedAnimTickOption),
        FIELD(ATrapActor, TrapStatus), FIELD(ATrapActor, TrapName), FIELD(ATrapActor, TrapType), FIELD(AReadyOrNotCharacter, bHasBeenReported),
        FIELD(AReadyOrNotGameState, AllItems), FIELD(AReadyOrNotGameState, AllReportableActors), FIELD(AReadyOrNotGameState, AllEvidenceActors),
        FIELD(ABaseItem, bInInventory), FIELD(ABaseItem, PreviousOwner), FIELD(ABaseItem, ItemMesh), FIELD(ABaseItem, ItemName), FIELD(ABaseItem, EvidenceComponent),
        FIELD(UEvidenceComponent, EvidenceState), FIELD(AEvidenceActor, EvidenceComponent), FIELD(AEvidenceActor, EvidenceName),
        FIELD(AIncapacitatedHuman, HumanMesh), FIELD(AIncapacitatedHuman, bIsDead), FIELD(AIncapacitatedHuman, bHasBeenReported),
        FIELD(AIncapacitatedHuman, MasterHumanInGroup), FIELD(AIncapacitatedHuman, Team),
        FIELD(AReportableActor, bReportableEnabled), FIELD(AReportableActor, bHasBeenReported), FIELD(AReportableActor, ReportableName),
    };

    // Every game function the code calls
    static const Function Functions[] = {
        FUNCTION(AActor, "Actor", K2_GetActorLocation), FUNCTION(AActor, "Actor", GetActorBounds), FUNCTION(USceneComponent, "SceneComponent", K2_GetComponentLocation),
        FUNCTION(USceneComponent, "SceneComponent", GetSocketLocation), FUNCTION(USkinnedMeshComponent, "SkinnedMeshComponent", GetNumBones),
        FUNCTION(USkinnedMeshComponent, "SkinnedMeshComponent", GetBoneName), FUNCTION(AController, "Controller", LineOfSightTo),
        FUNCTION(APlayerController, "PlayerController", ProjectWorldLocationToScreen),
        FUNCTION(APlayerCameraManager, "PlayerCameraManager", GetCameraLocation), FUNCTION(APlayerCameraManager, "PlayerCameraManager", GetCameraRotation),
        FUNCTION(UCanvas, "Canvas", K2_DrawBox), FUNCTION(UCanvas, "Canvas", K2_DrawLine), FUNCTION(UCanvas, "Canvas", K2_DrawText),
        FUNCTION(AHUD, "HUD", ReceiveDrawHUD),
        FUNCTION(AReadyOrNotCharacter, "ReadyOrNotCharacter", IsDeadOrUnconscious), FUNCTION(AReadyOrNotCharacter, "ReadyOrNotCharacter", IsArrested),
        FUNCTION(AReadyOrNotCharacter, "ReadyOrNotCharacter", IsSurrendered),
    };

    // Characteristics of the exe section holding this address, or 0 if it isn't inside the exe
    static DWORD SectionFlags(uintptr_t Rva)
    {
        const auto Base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto* Nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Base + reinterpret_cast<const IMAGE_DOS_HEADER*>(Base)->e_lfanew);
        const IMAGE_SECTION_HEADER* Section = IMAGE_FIRST_SECTION(Nt);
        for (WORD i = 0; i < Nt->FileHeader.NumberOfSections; i++)
        {
            if (Rva >= Section[i].VirtualAddress && Rva < static_cast<uintptr_t>(Section[i].VirtualAddress) + Section[i].Misc.VirtualSize)
                return Section[i].Characteristics;
        }
        return 0;
    }

    static bool CheckAddresses()
    {
        return (SectionFlags(SDK::Offsets::ProcessEvent) & IMAGE_SCN_MEM_EXECUTE) &&
               (SectionFlags(SDK::Offsets::AppendString) & IMAGE_SCN_MEM_EXECUTE) &&
               (SectionFlags(SDK::Offsets::GObjects) & IMAGE_SCN_MEM_WRITE);
    }

    // Object list looks real: sane size, and every sampled object knows its own position in it
    static Result CheckObjectList()
    {
        const SDK::TUObjectArray* Objects = SDK::UObject::GObjects.GetTypedPtr();
        const int Num = Objects->Num();
        if (Num < 1000) return Result::NotReady;
        if (Num > 20000000 || Objects->MaxElements < Num || Objects->NumChunks < (Num - 1) / SDK::TUObjectArray::ElementsPerChunk + 1)
            return Result::Mismatch;

        int Seen = 0;
        for (int i = 0; i < 1000; i++)
        {
            const SDK::UObject* Object = Objects->GetByIndex(i);
            if (!Object) continue;
            if (Object->Index != i) return Result::Mismatch;
            Seen++;
        }
        const SDK::UObject* First = Objects->GetByIndex(0);
        if (Seen < 500 || !First) return Result::NotReady;

        // Ties the function address, its table position and the object list to the same build
        const auto Actual = reinterpret_cast<uintptr_t>((*reinterpret_cast<void** const*>(First))[SDK::Offsets::ProcessEventIdx]);
        return Actual == SDK::InSDKUtils::GetImageBase() + SDK::Offsets::ProcessEvent ? Result::Match : Result::Mismatch;
    }

    static const SDK::FProperty* FindProperty(const SDK::UStruct* Class, const char* Name)
    {
        for (const SDK::FField* Property = Class->ChildProperties; Property; Property = Property->Next)
            if (Property->Name.ToString() == Name) return static_cast<const SDK::FProperty*>(Property);
        return nullptr;
    }

    static Result CheckNames(std::vector<std::string>& Problems)
    {
        // Classes load in as the game starts, so a missing one may just mean "too early"
        for (const Field& F : Fields)
        {
            if (!F.GetClass())
            {
                Problems.push_back(std::string("class ") + F.Class + " doesn't exist");
                return Result::NotReady;
            }
        }

        for (const Field& F : Fields)
        {
            const SDK::FProperty* Property = FindProperty(F.GetClass(), F.Name);
            const std::string FullName = std::string(F.Class) + "." + F.Name;
            if (!Property)
                Problems.push_back(FullName + " doesn't exist");
            else if (Property->Offset != static_cast<int>(F.Offset))
                Problems.push_back(FullName + " is at " + std::to_string(Property->Offset) + ", the SDK says " + std::to_string(F.Offset));
        }
        for (const Function& F : Functions)
        {
            if (!F.GetClass() || !F.GetClass()->GetFunction(F.Class, F.Name))
                Problems.push_back(std::string("function ") + F.Class + "." + F.Name + " doesn't exist");
        }
        return Problems.empty() ? Result::Match : Result::Mismatch;
    }

    static Result RunUnsafe(std::vector<std::string>& Problems)
    {
        const Result List = CheckObjectList();
        if (List == Result::Match) return CheckNames(Problems);
        Problems.push_back(List == Result::Mismatch ? "the game's object list isn't where the SDK says" : "the game's object list is empty");
        return List;
    }

    // Isolates SEH: a wrong address can point anywhere
    static Result RunGuarded(std::vector<std::string>& Problems)
    {
        __try
        {
            return RunUnsafe(Problems);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return Result::NotReady;
        }
    }

    Result Run(std::vector<std::string>& Problems)
    {
        Problems.clear();
        if (!CheckAddresses())
        {
            Problems.push_back("its main addresses don't fit this exe");
            return Result::Mismatch;
        }

        const Result Outcome = RunGuarded(Problems);
        if (Outcome == Result::NotReady && Problems.empty()) Problems.push_back("reading the game's object list failed");
        return Outcome;
    }
}
