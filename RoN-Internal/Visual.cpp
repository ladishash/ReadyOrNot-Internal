#define NOMINMAX
#include "Visual.hpp"
#include "Renderer.hpp"
#include "GameData.hpp"
#include "Config.hpp"
#include "Logger.hpp"
#include "BoxMath.hpp"
#include "Perf.hpp"
#include <excpt.h>
#include <cfloat>
#include <cmath>
#include <algorithm>
#include <vector>
#include <unordered_map>

// Specific Entity Headers go here
#include "SDK/CyberneticsSuspect_V2_classes.hpp"
#include "SDK/CyberneticsSwat_V2_classes.hpp"
#include "SDK/Cybernetics_Civilian_V2_classes.hpp"
#include "SDK/ReadyOrNot_classes.hpp"

namespace Visual
{
    struct TrapVisual {
        SDK::FVector Origin;  // Base position
        bool bDiscovered = false;
        int32_t MeshHandle = -1;
    };

    static std::unordered_map<void*, TrapVisual> s_TrapCache;
    struct SkeletonRig {
        SDK::FName Head;
        SDK::FName Neck;
        SDK::FName Spine3; // Upper spine / chest
        SDK::FName Spine2; // Mid spine
        SDK::FName Spine1; // Lower spine
        SDK::FName Pelvis;

        SDK::FName ClavicleL;
        SDK::FName UpperArmL;
        SDK::FName LowerArmL;
        SDK::FName HandL;

        SDK::FName ClavicleR;
        SDK::FName UpperArmR;
        SDK::FName LowerArmR;
        SDK::FName HandR;

        SDK::FName ThighL;
        SDK::FName CalfL;
        SDK::FName FootL;

        SDK::FName ThighR;
        SDK::FName CalfR;
        SDK::FName FootR;

        bool bDiscovered = false;
    };

    static std::unordered_map<void*, SkeletonRig> s_RigCache;

    // Every line opens the log file, which is slow enough to notice in game
    template <typename... Args>
    static void LogVerbose(const char* Format, Args... Values)
    {
        if (Config::Get().Debug.bVerboseLog) Logger::Log(Format, Values...);
    }

    SkeletonRig DiscoverRig(SDK::USkeletalMeshComponent* Mesh)
    {
        SkeletonRig Rig{};
        if (!Mesh) return Rig;

        int NumBones = Mesh->GetNumBones();
        LogVerbose("[*] Auto-discovering skeleton for mesh '%s' (%d bones)...", Mesh->GetName().c_str(), NumBones);

        std::vector<std::pair<int, SDK::FName>> SpineBones;

        auto ToLower = [](const std::string& str) {
            std::string s;
            for (char c : str) s += (char)std::tolower(static_cast<unsigned char>(c));
            return s;
        };

        auto IsLeft = [](const std::string& s) {
            return (s.find("_l") != std::string::npos || 
                    s.find("l_") != std::string::npos || 
                    s.find("left") != std::string::npos ||
                    s.find(".l") != std::string::npos);
        };

        auto IsRight = [](const std::string& s) {
            return (s.find("_r") != std::string::npos || 
                    s.find("r_") != std::string::npos || 
                    s.find("right") != std::string::npos ||
                    s.find(".r") != std::string::npos);
        };

        for (int i = 0; i < NumBones; ++i)
        {
            SDK::FName BName = Mesh->GetBoneName(i);
            std::string RawName = BName.ToString();
            std::string Lower = ToLower(RawName);

            // Skip IK, weapon, and attachment bones
            if (Lower.find("ik_") != std::string::npos || 
                Lower.find("weapon") != std::string::npos ||
                Lower.find("attach") != std::string::npos ||
                Lower.find("camera") != std::string::npos)
            {
                continue;
            }

            // Head (skip headwear/headphones)
            if (Rig.Head.IsNone() && Lower.find("head") != std::string::npos && 
                Lower.find("wear") == std::string::npos && Lower.find("phone") == std::string::npos)
            {
                Rig.Head = BName;
                LogVerbose("  [+] Bone Head: %s", RawName.c_str());
                continue;
            }

            // Neck
            if (Rig.Neck.IsNone() && Lower.find("neck") != std::string::npos)
            {
                Rig.Neck = BName;
                LogVerbose("  [+] Bone Neck: %s", RawName.c_str());
                continue;
            }

            // Pelvis / Hips
            if (Rig.Pelvis.IsNone() && (Lower.find("pelvis") != std::string::npos || Lower.find("hips") != std::string::npos || Lower.find("hip") != std::string::npos))
            {
                Rig.Pelvis = BName;
                LogVerbose("  [+] Bone Pelvis: %s", RawName.c_str());
                continue;
            }

            // Spine / Torso
            if (Lower.find("spine") != std::string::npos || Lower.find("chest") != std::string::npos || Lower.find("torso") != std::string::npos)
            {
                SpineBones.push_back({ i, BName });
                continue;
            }

            // Left side limbs
            if (IsLeft(Lower))
            {
                if (Rig.ClavicleL.IsNone() && (Lower.find("clavicle") != std::string::npos || Lower.find("shoulder") != std::string::npos || Lower.find("collar") != std::string::npos))
                {
                    Rig.ClavicleL = BName;
                    LogVerbose("  [+] Bone ClavicleL: %s", RawName.c_str());
                }
                else if (Rig.UpperArmL.IsNone() && (Lower.find("upperarm") != std::string::npos || Lower.find("upper_arm") != std::string::npos || (Lower.find("arm") != std::string::npos && Lower.find("lower") == std::string::npos && Lower.find("fore") == std::string::npos)))
                {
                    Rig.UpperArmL = BName;
                    LogVerbose("  [+] Bone UpperArmL: %s", RawName.c_str());
                }
                else if (Rig.LowerArmL.IsNone() && (Lower.find("lowerarm") != std::string::npos || Lower.find("lower_arm") != std::string::npos || Lower.find("forearm") != std::string::npos || Lower.find("fore_arm") != std::string::npos))
                {
                    Rig.LowerArmL = BName;
                    LogVerbose("  [+] Bone LowerArmL: %s", RawName.c_str());
                }
                else if (Rig.HandL.IsNone() && (Lower.find("hand") != std::string::npos || Lower.find("wrist") != std::string::npos))
                {
                    Rig.HandL = BName;
                    LogVerbose("  [+] Bone HandL: %s", RawName.c_str());
                }
                else if (Rig.ThighL.IsNone() && (Lower.find("thigh") != std::string::npos || Lower.find("upperleg") != std::string::npos || Lower.find("upper_leg") != std::string::npos || (Lower.find("leg") != std::string::npos && Lower.find("lower") == std::string::npos && Lower.find("calf") == std::string::npos)))
                {
                    Rig.ThighL = BName;
                    LogVerbose("  [+] Bone ThighL: %s", RawName.c_str());
                }
                else if (Rig.CalfL.IsNone() && (Lower.find("calf") != std::string::npos || Lower.find("knee") != std::string::npos || Lower.find("lowerleg") != std::string::npos || Lower.find("lower_leg") != std::string::npos || Lower.find("shin") != std::string::npos))
                {
                    Rig.CalfL = BName;
                    LogVerbose("  [+] Bone CalfL: %s", RawName.c_str());
                }
                else if (Rig.FootL.IsNone() && (Lower.find("foot") != std::string::npos || Lower.find("ankle") != std::string::npos || Lower.find("toe") != std::string::npos))
                {
                    Rig.FootL = BName;
                    LogVerbose("  [+] Bone FootL: %s", RawName.c_str());
                }
            }
            // Right side limbs
            else if (IsRight(Lower))
            {
                if (Rig.ClavicleR.IsNone() && (Lower.find("clavicle") != std::string::npos || Lower.find("shoulder") != std::string::npos || Lower.find("collar") != std::string::npos))
                {
                    Rig.ClavicleR = BName;
                    LogVerbose("  [+] Bone ClavicleR: %s", RawName.c_str());
                }
                else if (Rig.UpperArmR.IsNone() && (Lower.find("upperarm") != std::string::npos || Lower.find("upper_arm") != std::string::npos || (Lower.find("arm") != std::string::npos && Lower.find("lower") == std::string::npos && Lower.find("fore") == std::string::npos)))
                {
                    Rig.UpperArmR = BName;
                    LogVerbose("  [+] Bone UpperArmR: %s", RawName.c_str());
                }
                else if (Rig.LowerArmR.IsNone() && (Lower.find("lowerarm") != std::string::npos || Lower.find("lower_arm") != std::string::npos || Lower.find("forearm") != std::string::npos || Lower.find("fore_arm") != std::string::npos))
                {
                    Rig.LowerArmR = BName;
                    LogVerbose("  [+] Bone LowerArmR: %s", RawName.c_str());
                }
                else if (Rig.HandR.IsNone() && (Lower.find("hand") != std::string::npos || Lower.find("wrist") != std::string::npos))
                {
                    Rig.HandR = BName;
                    LogVerbose("  [+] Bone HandR: %s", RawName.c_str());
                }
                else if (Rig.ThighR.IsNone() && (Lower.find("thigh") != std::string::npos || Lower.find("upperleg") != std::string::npos || Lower.find("upper_leg") != std::string::npos || (Lower.find("leg") != std::string::npos && Lower.find("lower") == std::string::npos && Lower.find("calf") == std::string::npos)))
                {
                    Rig.ThighR = BName;
                    LogVerbose("  [+] Bone ThighR: %s", RawName.c_str());
                }
                else if (Rig.CalfR.IsNone() && (Lower.find("calf") != std::string::npos || Lower.find("knee") != std::string::npos || Lower.find("lowerleg") != std::string::npos || Lower.find("lower_leg") != std::string::npos || Lower.find("shin") != std::string::npos))
                {
                    Rig.CalfR = BName;
                    LogVerbose("  [+] Bone CalfR: %s", RawName.c_str());
                }
                else if (Rig.FootR.IsNone() && (Lower.find("foot") != std::string::npos || Lower.find("ankle") != std::string::npos || Lower.find("toe") != std::string::npos))
                {
                    Rig.FootR = BName;
                    LogVerbose("  [+] Bone FootR: %s", RawName.c_str());
                }
            }
        }

        // Sort spines by index (lowest = lower back, highest = chest)
        if (!SpineBones.empty())
        {
            std::sort(SpineBones.begin(), SpineBones.end(), [](const auto& a, const auto& b) {
                return a.first < b.first;
            });

            if (SpineBones.size() == 1)
            {
                Rig.Spine3 = SpineBones[0].second;
            }
            else if (SpineBones.size() == 2)
            {
                Rig.Spine1 = SpineBones[0].second;
                Rig.Spine3 = SpineBones[1].second;
            }
            else
            {
                Rig.Spine1 = SpineBones[0].second;
                Rig.Spine2 = SpineBones[SpineBones.size() / 2].second;
                Rig.Spine3 = SpineBones.back().second;
            }
            LogVerbose("  [+] Spines configured: %d found. Chest bone: %s", (int)SpineBones.size(), Rig.Spine3.ToString().c_str());
        }

        // Diagnostic: If core bones are missing, log all mesh bones so we can inspect
        if (Rig.Head.IsNone() || Rig.Neck.IsNone() || Rig.Pelvis.IsNone())
        {
            Logger::Log("[!] Warning: Some core bones not identified (VerboseLog=1 lists them all)");
            for (int i = 0; i < NumBones; ++i)
            {
                LogVerbose("     [%d] %s", i, Mesh->GetBoneName(i).ToString().c_str());
            }
        }

        Rig.bDiscovered = true;
        return Rig;
    }

    // Bones for this mesh, or null while the mesh hasn't loaded yet
    static const SkeletonRig* GetRig(SDK::USkeletalMeshComponent* Mesh)
    {
        void* AssetKey = Mesh->SkeletalMeshAsset ? static_cast<void*>(Mesh->SkeletalMeshAsset) : static_cast<void*>(Mesh);
        auto it = s_RigCache.find(AssetKey);
        if (it == s_RigCache.end())
        {
            if (Mesh->GetNumBones() <= 0) return nullptr;
            it = s_RigCache.emplace(AssetKey, DiscoverRig(Mesh)).first;
        }
        return &it->second;
    }

    // Longest gap (cm) between joined bones, and from the pelvis to any bone, on a body in one piece.
    // Blown off heads and limbs end up further away than this.
    static constexpr double MaxBoneLength = 75.0;
    static constexpr double MaxBodyReach = 150.0;

    // Also false for broken (NaN) positions
    static bool IsWithin(const SDK::FVector& A, const SDK::FVector& B, double Limit)
    {
        const double X = A.X - B.X, Y = A.Y - B.Y, Z = A.Z - B.Z;
        return X * X + Y * Y + Z * Z <= Limit * Limit;
    }

    struct ScreenPoint {
        SDK::FVector World;
        SDK::FVector2D Pos;
        bool bValid = false;
    };

    void DrawSkeleton(SDK::UCanvas* Canvas, SDK::APlayerController* PC, SDK::USkeletalMeshComponent* Mesh, SDK::FLinearColor Color, float Thickness)
    {
        if (!Canvas || !PC || !Mesh) return;

        const SkeletonRig* FoundRig = GetRig(Mesh);
        if (!FoundRig) return;
        const SkeletonRig& Rig = *FoundRig;

        auto ProjectBone = [&](SDK::FName BoneName) -> ScreenPoint {
            ScreenPoint Pt{};
            if (BoneName.IsNone()) return Pt;
            Pt.World = Mesh->GetSocketLocation(BoneName);
            if (Renderer::WorldToScreen(PC, Pt.World, Pt.Pos))
            {
                Pt.bValid = true;
            }
            return Pt;
        };

        ScreenPoint HeadPt = ProjectBone(Rig.Head);
        ScreenPoint NeckPt = ProjectBone(Rig.Neck);
        ScreenPoint Spine3Pt = ProjectBone(Rig.Spine3);
        ScreenPoint Spine2Pt = ProjectBone(Rig.Spine2);
        ScreenPoint Spine1Pt = ProjectBone(Rig.Spine1);
        ScreenPoint PelvisPt = ProjectBone(Rig.Pelvis);

        ScreenPoint ClavicleLPt = ProjectBone(Rig.ClavicleL);
        ScreenPoint UpperArmLPt = ProjectBone(Rig.UpperArmL);
        ScreenPoint LowerArmLPt = ProjectBone(Rig.LowerArmL);
        ScreenPoint HandLPt = ProjectBone(Rig.HandL);

        ScreenPoint ClavicleRPt = ProjectBone(Rig.ClavicleR);
        ScreenPoint UpperArmRPt = ProjectBone(Rig.UpperArmR);
        ScreenPoint LowerArmRPt = ProjectBone(Rig.LowerArmR);
        ScreenPoint HandRPt = ProjectBone(Rig.HandR);

        ScreenPoint ThighLPt = ProjectBone(Rig.ThighL);
        ScreenPoint CalfLPt = ProjectBone(Rig.CalfL);
        ScreenPoint FootLPt = ProjectBone(Rig.FootL);

        ScreenPoint ThighRPt = ProjectBone(Rig.ThighR);
        ScreenPoint CalfRPt = ProjectBone(Rig.CalfR);
        ScreenPoint FootRPt = ProjectBone(Rig.FootR);

        auto DrawLine = [&](const ScreenPoint& A, const ScreenPoint& B) -> bool {
            if (A.bValid && B.bValid && IsWithin(A.World, B.World, MaxBoneLength))
            {
                Renderer::DrawLine(Canvas, A.Pos, B.Pos, Thickness, Color);
                return true;
            }
            return false;
        };

        // Center / Spine Column
        DrawLine(HeadPt, NeckPt);
        if (!DrawLine(NeckPt, Spine3Pt))
            DrawLine(HeadPt, Spine3Pt);

        if (!DrawLine(Spine3Pt, Spine2Pt))
            DrawLine(Spine3Pt, PelvisPt);
        else if (!DrawLine(Spine2Pt, Spine1Pt))
            DrawLine(Spine2Pt, PelvisPt);
        else
            DrawLine(Spine1Pt, PelvisPt);

        // Left Arm
        if (!DrawLine(Spine3Pt, ClavicleLPt) || !DrawLine(ClavicleLPt, UpperArmLPt))
            DrawLine(Spine3Pt, UpperArmLPt);

        DrawLine(UpperArmLPt, LowerArmLPt);
        DrawLine(LowerArmLPt, HandLPt);

        // Right Arm
        if (!DrawLine(Spine3Pt, ClavicleRPt) || !DrawLine(ClavicleRPt, UpperArmRPt))
            DrawLine(Spine3Pt, UpperArmRPt);

        DrawLine(UpperArmRPt, LowerArmRPt);
        DrawLine(LowerArmRPt, HandRPt);

        // Left Leg
        DrawLine(PelvisPt, ThighLPt);
        DrawLine(ThighLPt, CalfLPt);
        DrawLine(CalfLPt, FootLPt);

        // Right Leg
        DrawLine(PelvisPt, ThighRPt);
        DrawLine(ThighRPt, CalfRPt);
        DrawLine(CalfRPt, FootRPt);

        // Head Circle (centered properly over the face/cranium)
        if (Config::Get().Visual.bSkeletonHeadCircle && !Rig.Head.IsNone())
        {
            SDK::FVector HeadWorld = HeadPt.World;
            SDK::FVector CenterOfHeadWorld = HeadWorld;
            if (!Rig.Neck.IsNone())
            {
                SDK::FVector NeckWorld = NeckPt.World;
                if (!IsWithin(HeadWorld, NeckWorld, MaxBoneLength)) return; // No head left to circle
                SDK::FVector Dir = HeadWorld - NeckWorld;
                // Move from jaw/neck pivot up into the skull/face
                CenterOfHeadWorld = HeadWorld + (Dir * 0.70f);
            }
            else
            {
                CenterOfHeadWorld.Z += 12.0;
            }

            SDK::FVector2D CenterScreen;
            if (Renderer::WorldToScreen(PC, CenterOfHeadWorld, CenterScreen))
            {
                float Radius = 6.0f;
                if (HeadPt.bValid && NeckPt.bValid)
                {
                    float DiffX = static_cast<float>(HeadPt.Pos.X - NeckPt.Pos.X);
                    float DiffY = static_cast<float>(HeadPt.Pos.Y - NeckPt.Pos.Y);
                    Radius = std::sqrt(DiffX * DiffX + DiffY * DiffY) * 0.85f;
                    if (Radius < 2.0f) Radius = 2.0f;
                    if (Radius > 40.0f) Radius = 40.0f;
                }
                Renderer::DrawCircle(Canvas, CenterScreen, Radius, 16, Thickness, Color);
            }
        }
    }

    SDK::FLinearColor GetColorFromType(EEntityType Type, EEntityStatus Status)
    {
        if (Status == EEntityStatus::Dead) return { 0.4f, 0.4f, 0.4f, 1.0f };
        if (Status == EEntityStatus::TrapDisabled) return { 0.4f, 0.4f, 0.4f, 1.0f };
        if (Status == EEntityStatus::Surrendered) {
             Config::Color C = Config::Get().Visual.ColSurrendered;
             return { C.R, C.G, C.B, C.A };
        }
        if (Status == EEntityStatus::Arrested) {
             Config::Color C = Config::Get().Visual.ColArrested;
             return { C.R, C.G, C.B, C.A };
        }

        Config::Color C = { 1.0f, 1.0f, 1.0f, 1.0f };
        switch (Type)
        {
            case EEntityType::Suspect: C = Config::Get().Visual.ColSuspect; break;
            case EEntityType::Civilian: C = Config::Get().Visual.ColCivilian; break;
            case EEntityType::Ally: C = Config::Get().Visual.ColAlly; break;
            case EEntityType::Trap: C = Config::Get().Visual.ColTrap; break;
            case EEntityType::Evidence: C = Config::Get().Visual.ColEvidence; break;
            case EEntityType::DroppedWeapon: C = Config::Get().Visual.ColDroppedWeapon; break;
            case EEntityType::Reportable: C = Config::Get().Visual.ColReportable; break;
        }
        return { C.R, C.G, C.B, C.A };
    }

    static BoxMath::Vec ToVec(const SDK::FVector& V) { return { V.X, V.Y, V.Z }; }
    static SDK::FVector ToFVector(const BoxMath::Vec& V)
    {
        SDK::FVector Out;
        Out.X = V.X; Out.Y = V.Y; Out.Z = V.Z;
        return Out;
    }

    static bool IsPerson(EEntityType Type)
    {
        return Type == EEntityType::Suspect || Type == EEntityType::Civilian || Type == EEntityType::Ally;
    }

    // The mesh of someone lying down, or null for everything else
    static SDK::USkeletalMeshComponent* GetBodyMesh(const CachedEntity& Entity)
    {
        if (Entity.Type == EEntityType::Injured)
            return static_cast<SDK::AIncapacitatedHuman*>(Entity.Actor)->HumanMesh;
        if (IsPerson(Entity.Type) && Entity.Status == EEntityStatus::Dead)
            return static_cast<SDK::ACharacter*>(Entity.Actor)->Mesh;
        return nullptr;
    }

    // Where the thing really is. Bodies and dropped guns get moved by physics, and the
    // actor's own position stays behind when that happens.
    static SDK::FVector GetLocation(const CachedEntity& Entity)
    {
        if (Entity.Type == EEntityType::DroppedWeapon)
        {
            if (auto* Mesh = static_cast<SDK::ABaseItem*>(Entity.Actor)->ItemMesh)
                return Mesh->K2_GetComponentLocation();
        }
        else if (auto* Mesh = GetBodyMesh(Entity))
        {
            const SkeletonRig* Rig = GetRig(Mesh);
            return Rig && !Rig->Pelvis.IsNone() ? Mesh->GetSocketLocation(Rig->Pelvis) : Mesh->K2_GetComponentLocation();
        }
        return Entity.Actor->K2_GetActorLocation();
    }

    struct ScreenBox { float X, Y, Width, Height; };

    // Box around a body as it is lying, from its bones
    static bool GetBodyBox(SDK::APlayerController* PC, SDK::USkeletalMeshComponent* Mesh, ScreenBox& Box)
    {
        const SkeletonRig* Rig = GetRig(Mesh);
        if (!Rig) return false;

        const bool bHasPelvis = !Rig->Pelvis.IsNone();
        const SDK::FVector Pelvis = bHasPelvis ? Mesh->GetSocketLocation(Rig->Pelvis) : SDK::FVector();

        double MinX = DBL_MAX, MinY = DBL_MAX, MaxX = -DBL_MAX, MaxY = -DBL_MAX;
        int Found = 0;
        for (const SDK::FName& Bone : { Rig->Head, Rig->Neck, Rig->Spine3, Rig->Pelvis, Rig->UpperArmL, Rig->LowerArmL, Rig->HandL,
                                        Rig->UpperArmR, Rig->LowerArmR, Rig->HandR, Rig->ThighL, Rig->CalfL, Rig->FootL,
                                        Rig->ThighR, Rig->CalfR, Rig->FootR })
        {
            SDK::FVector2D Point;
            if (Bone.IsNone()) continue;
            const SDK::FVector World = Mesh->GetSocketLocation(Bone);
            if (bHasPelvis && !IsWithin(World, Pelvis, MaxBodyReach)) continue;
            if (!Renderer::WorldToScreen(PC, World, Point)) continue;
            MinX = std::min(MinX, Point.X); MaxX = std::max(MaxX, Point.X);
            MinY = std::min(MinY, Point.Y); MaxY = std::max(MaxY, Point.Y);
            Found++;
        }
        if (Found < 3) return false;

        // Bones run through the middle of the limbs, so leave some room around them
        const double Pad = 4.0 + 0.08 * std::max(MaxX - MinX, MaxY - MinY);
        Box = { static_cast<float>(MinX - Pad), static_cast<float>(MinY - Pad),
                static_cast<float>(MaxX - MinX + 2 * Pad), static_cast<float>(MaxY - MinY + 2 * Pad) };
        return true;
    }

    // Box around everything a trap is made of, including its wire
    static bool GetTrapBox(SDK::APlayerController* PC, const BoxMath::Camera& Camera, SDK::AActor* Trap, ScreenBox& Box)
    {
        SDK::FVector Origin, Extent;
        Trap->GetActorBounds(false, &Origin, &Extent, true);

        // Nothing loaded yet, or some invisible part makes it far bigger than any real trap
        const double Largest = std::max({ Extent.X, Extent.Y, Extent.Z });
        if (Largest < 1.0 || Largest > 300.0) return false;

        const BoxMath::Vec Center = ToVec(Origin);
        if (Camera.Depth(Center) <= BoxMath::NearDepth) return false;

        double MinX = DBL_MAX, MinY = DBL_MAX, MaxX = -DBL_MAX, MaxY = -DBL_MAX;
        for (int i = 0; i < 8; i++)
        {
            const BoxMath::Vec Corner = BoxMath::Add(Center, BoxMath::Corner(ToVec(Extent), i));
            SDK::FVector2D Point;
            if (!Renderer::WorldToScreen(PC, ToFVector(BoxMath::PullInFront(Camera, Center, Corner)), Point)) return false;
            MinX = std::min(MinX, Point.X); MaxX = std::max(MaxX, Point.X);
            MinY = std::min(MinY, Point.Y); MaxY = std::max(MaxY, Point.Y);
        }

        // Keep far away traps big enough to notice
        const double PadX = std::max(3.0, (12.0 - (MaxX - MinX)) * 0.5), PadY = std::max(3.0, (12.0 - (MaxY - MinY)) * 0.5);
        Box = { static_cast<float>(MinX - PadX), static_cast<float>(MinY - PadY),
                static_cast<float>(MaxX - MinX + 2 * PadX), static_cast<float>(MaxY - MinY + 2 * PadY) };
        return true;
    }

    // Box of a fixed real-world size around a point. Returns false only if the point is behind the camera.
    static bool GetFixedBox(SDK::APlayerController* PC, const BoxMath::Camera& Camera, const SDK::FVector& Origin,
                            float HalfHeight, float HalfWidth, bool bSquare, ScreenBox& Box)
    {
        const BoxMath::Vec Center = ToVec(Origin);
        if (Camera.Depth(Center) <= BoxMath::NearDepth) return false;

        const BoxMath::Vec Side = BoxMath::Mul(Camera.Right, HalfWidth);
        SDK::FVector2D Middle, Left, Right;
        if (!Renderer::WorldToScreen(PC, Origin, Middle) ||
            !Renderer::WorldToScreen(PC, ToFVector(BoxMath::Sub(Center, Side)), Left) ||
            !Renderer::WorldToScreen(PC, ToFVector(BoxMath::Add(Center, Side)), Right)) return false;
        const double Width = std::abs(Right.X - Left.X);

        double Top = Middle.Y - Width * 0.5, Bottom = Middle.Y + Width * 0.5;
        if (!bSquare)
        {
            // Up close the head or feet can be behind the camera, so pull them into view first
            SDK::FVector2D Head, Feet;
            const BoxMath::Vec Up{ 0, 0, HalfHeight };
            if (!Renderer::WorldToScreen(PC, ToFVector(BoxMath::PullInFront(Camera, Center, BoxMath::Add(Center, Up))), Head) ||
                !Renderer::WorldToScreen(PC, ToFVector(BoxMath::PullInFront(Camera, Center, BoxMath::Sub(Center, Up))), Feet)) return false;
            Top = std::min(Head.Y, Feet.Y);
            Bottom = std::max(Head.Y, Feet.Y);
        }

        Box = { static_cast<float>(Middle.X - Width * 0.5), static_cast<float>(Top), static_cast<float>(Width), static_cast<float>(Bottom - Top) };
        return true;
    }

    static bool IsTypeEnabled(EEntityType Type)
    {
        const auto& Settings = Config::Get().Visual;
        switch (Type)
        {
            case EEntityType::Trap: return Settings.bTraps;
            case EEntityType::Evidence: return Settings.bEvidence;
            case EEntityType::DroppedWeapon: return Settings.bDroppedWeapon;
            case EEntityType::Reportable:
            case EEntityType::Injured: return Settings.bReportable;
            default: return true;
        }
    }

    // Meshes we made the game keep animating, with the setting they had before
    static std::unordered_map<SDK::USkinnedMeshComponent*, SDK::EVisibilityBasedAnimTickOption> s_ForcedMeshes;

    // Bones of people behind walls only move if we ask for it. That costs the game time, so only do it while needed.
    static void SetBoneUpdates(SDK::USkinnedMeshComponent* Mesh, bool bForce)
    {
        constexpr auto Always = SDK::EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        if (bForce)
        {
            if (Mesh->VisibilityBasedAnimTickOption == Always) return;
            s_ForcedMeshes.insert_or_assign(Mesh, Mesh->VisibilityBasedAnimTickOption);
            Mesh->VisibilityBasedAnimTickOption = Always;
        }
        else if (auto it = s_ForcedMeshes.find(Mesh); it != s_ForcedMeshes.end())
        {
            Mesh->VisibilityBasedAnimTickOption = it->second;
            s_ForcedMeshes.erase(it);
        }
    }

    static bool WantsSkeleton(const CachedEntity& Entity)
    {
        const auto& Settings = Config::Get().Visual;
        if (!Settings.bEnabled || !Settings.bSkeleton || !IsPerson(Entity.Type)) return false;
        if (Entity.Status != EEntityStatus::Dead || Settings.bSkeletonDead) return true;

        // Dead suspects still show skeleton until they are reported to TOC
        return Entity.Type == EEntityType::Suspect && Settings.bSkeletonDeadSuspect && Entity.bNeedsReport;
    }

    // Generous size (cm), so nothing disappears at the edge of the screen
    static double GetRadius(EEntityType Type)
    {
        if (Type == EEntityType::Trap) return 350.0;
        return IsPerson(Type) || Type == EEntityType::Injured ? 170.0 : 60.0;
    }

    // Returns false if the entity is off screen
    bool DrawEntity(SDK::UCanvas* Canvas, SDK::APlayerController* PC, const BoxMath::Camera& Camera, const CachedEntity& Entity)
    {
        if (!IsTypeEnabled(Entity.Type)) return false;

        const SDK::FVector Location = GetLocation(Entity);
        const bool bOnScreen = Camera.CanSee(ToVec(Location), GetRadius(Entity.Type));
        const bool bDrawSkeleton = bOnScreen && WantsSkeleton(Entity);

        SDK::USkeletalMeshComponent* PersonMesh = IsPerson(Entity.Type) ? static_cast<SDK::ACharacter*>(Entity.Actor)->Mesh : nullptr;
        if (PersonMesh) SetBoneUpdates(PersonMesh, bDrawSkeleton);
        if (!bOnScreen) return false;

        // People who still need reporting stand out like any other reportable, instead of dead grey
        SDK::FLinearColor Color = Entity.bNeedsReport
            ? GetColorFromType(EEntityType::Reportable, EEntityStatus::Active)
            : GetColorFromType(Entity.Type, Entity.Status);
        if (!Entity.bVisible && Config::Get().Visual.bWallColors)
        {
            const float Brightness = Config::Get().Visual.HiddenBrightness;
            Color.R *= Brightness; Color.G *= Brightness; Color.B *= Brightness;
        }

        if (bDrawSkeleton && PersonMesh)
            DrawSkeleton(Canvas, PC, PersonMesh, Color, Config::Get().Visual.SkeletonThickness);

        // Traps have nothing else to show where they are, so their outline stays when boxes are off
        const bool bDrawBox = Config::Get().Visual.bBox || Entity.Type == EEntityType::Trap;

        // 2D Box Visual. Names use the box position too, and stay when only the boxes are off.
        const bool bDrawName = Config::Get().Visual.bNameTags && !Entity.Name.empty();
        if (bDrawBox || bDrawName)
        {
            // If Suspect-only mode is enabled, only show box for living suspects
            if (Config::Get().Visual.bBoxSuspectOnly)
            {
                if (Entity.Type != EEntityType::Suspect || Entity.Status == EEntityStatus::Dead)
                {
                    return true;
                }
            }

            const bool bPerson = IsPerson(Entity.Type);
            ScreenBox Box;
            bool bHasBox = false;

            if (auto* Mesh = GetBodyMesh(Entity))
            {
                bHasBox = GetBodyBox(PC, Mesh, Box);
            }
            else if (Entity.Type == EEntityType::Trap)
            {
                bHasBox = GetTrapBox(PC, Camera, Entity.Actor, Box);
            }

            if (!bHasBox)
            {
                float HalfHeight = 90.0f, HalfWidth = 45.0f;
                switch (Entity.Type)
                {
                    case EEntityType::Trap: HalfHeight = 25.0f; HalfWidth = 12.5f; break;
                    case EEntityType::Evidence:
                    case EEntityType::DroppedWeapon: HalfHeight = HalfWidth = 15.0f; break;
                    case EEntityType::Reportable: HalfHeight = HalfWidth = 30.0f; break;
                    case EEntityType::Injured: HalfHeight = HalfWidth = 45.0f; break;
                    default: break;
                }
                const bool bSquare = !bPerson && Entity.Type != EEntityType::Trap;
                bHasBox = GetFixedBox(PC, Camera, Location, HalfHeight, HalfWidth, bSquare, Box);
            }

            if (bHasBox)
            {
                if (bDrawBox)
                    Renderer::DrawBox(Canvas, { Box.X, Box.Y }, { Box.Width, Box.Height }, Config::Get().Visual.BoxThickness, Color);
                if (bDrawName)
                    Renderer::DrawString(Canvas, Entity.Name, { Box.X + Box.Width * 0.5f, Box.Y + Box.Height + 2.0f }, Color, true);
            }
        }
        return true;
    }

    // Isolates SEH so one bad entity can't stop the rest from drawing
    static bool TryDrawEntity(SDK::UCanvas* Canvas, SDK::APlayerController* PC, const BoxMath::Camera& Camera, const CachedEntity& Entity)
    {
        __try
        {
            return DrawEntity(Canvas, PC, Camera, Entity);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    static bool TryLineOfSight(SDK::APlayerController* PC, const SDK::FVector& From, const CachedEntity& Entity)
    {
        __try
        {
            return PC->LineOfSightTo(Entity.Actor, From, false);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return true;
        }
    }

    // Each check shoots rays through the level, so only do a few per frame: the ones that waited longest
    static void RefreshVisibility(SDK::APlayerController* PC, const BoxMath::Camera& Camera, std::vector<CachedEntity*>& OnScreen)
    {
        constexpr size_t PerFrame = 4;
        constexpr double MinAgeMs = 100.0;

        const size_t Count = std::min(PerFrame, OnScreen.size());
        std::partial_sort(OnScreen.begin(), OnScreen.begin() + Count, OnScreen.end(),
            [](const CachedEntity* A, const CachedEntity* B) { return A->VisibleCheckedAt < B->VisibleCheckedAt; });

        const double Now = Perf::NowMs();
        const SDK::FVector From = ToFVector(Camera.Location);
        for (size_t i = 0; i < Count && Now - OnScreen[i]->VisibleCheckedAt > MinAgeMs; i++)
        {
            OnScreen[i]->bVisible = TryLineOfSight(PC, From, *OnScreen[i]);
            OnScreen[i]->VisibleCheckedAt = Now;
        }
    }

    static void TryRestoreBoneUpdates(const CachedEntity& Entity)
    {
        __try
        {
            if (auto* Mesh = static_cast<SDK::ACharacter*>(Entity.Actor)->Mesh) SetBoneUpdates(Mesh, false);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    static bool TryGetDistance(const BoxMath::Camera& Camera, const CachedEntity& Entity, double& Meters)
    {
        __try
        {
            const BoxMath::Vec Offset = BoxMath::Sub(ToVec(GetLocation(Entity)), Camera.Location);
            Meters = std::sqrt(BoxMath::Dot(Offset, Offset)) / 100.0;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // Set once this level has shown a suspect or civilian, so the counter stays out of menus
    static bool s_bMissionSeen = false;

    static std::vector<std::string> s_CounterLines;
    static double s_CountedAt = 0;

    static void CountWhatsLeft(const BoxMath::Camera& Camera, const std::vector<CachedEntity>& Entities)
    {
        s_CounterLines.clear();

        struct Row { const char* Label; bool bShowNearest; int Count = 0; double Nearest = DBL_MAX; };
        Row Suspects{ "Suspects", false }, Civilians{ "Civilians", false }, Reports{ "To report", true },
            Guns{ "Guns", true }, Evidence{ "Evidence", true };

        for (const CachedEntity& Entity : Entities)
        {
            if (!GameData::IsAlive(Entity)) continue;

            Row* Target = nullptr;
            if (Entity.Type == EEntityType::Suspect || Entity.Type == EEntityType::Civilian)
            {
                s_bMissionSeen = true;
                if (Entity.Status == EEntityStatus::Active || Entity.Status == EEntityStatus::Surrendered) Target = Entity.Type == EEntityType::Suspect ? &Suspects : &Civilians;
            }
            if (Entity.bNeedsReport) Target = &Reports;
            else if (Entity.bIsGun) Target = &Guns;
            else if (Entity.Type == EEntityType::Evidence) Target = &Evidence;
            if (!Target) continue;

            Target->Count++;
            double Meters;
            if (Target->bShowNearest && TryGetDistance(Camera, Entity, Meters)) Target->Nearest = std::min(Target->Nearest, Meters);
        }
        if (!s_bMissionSeen) return;

        bool bAnyLeft = false;
        for (const Row* R : { &Suspects, &Civilians, &Reports, &Guns, &Evidence })
        {
            if (R->Count == 0) continue;
            bAnyLeft = true;
            std::string Text = std::string(R->Label) + ": " + std::to_string(R->Count);
            if (R->Nearest != DBL_MAX) Text += " (nearest " + std::to_string(static_cast<int>(R->Nearest + 0.5)) + "m)";
            s_CounterLines.push_back(Text);
        }
        if (!bAnyLeft) s_CounterLines.push_back("Nothing left");
    }

    // "What's left" list in the top left corner
    static void DrawCounter(SDK::UCanvas* Canvas, const BoxMath::Camera& Camera, const std::vector<CachedEntity>& Entities)
    {
        const double Now = Perf::NowMs();
        if (Now - s_CountedAt > 200.0)
        {
            CountWhatsLeft(Camera, Entities);
            s_CountedAt = Now;
        }

        float Y = 40.0f;
        for (const std::string& Line : s_CounterLines)
        {
            Renderer::DrawString(Canvas, Line, { 30.0f, Y }, { 1.0f, 1.0f, 1.0f, 1.0f }, false);
            Y += 22.0f;
        }
    }

    void OnLevelChange()
    {
        s_RigCache.clear();
        s_ForcedMeshes.clear();
        s_CounterLines.clear();
        s_CountedAt = 0;
        s_bMissionSeen = false;
    }

    static bool s_bFastProjection = false;

    void Draw(SDK::UCanvas* Canvas)
    {
        const auto& Settings = Config::Get().Visual;
        if (!Canvas) return;

        // Only the game thread (us) changes this list, so using it here needs no lock
        std::vector<CachedEntity>& Entities = GameData::CachedEntities;

        if (!Settings.bEnabled && !s_ForcedMeshes.empty())
        {
            for (const CachedEntity& Entity : Entities)
                if (IsPerson(Entity.Type) && GameData::IsAlive(Entity)) TryRestoreBoneUpdates(Entity);
            s_ForcedMeshes.clear();
        }
        if (!Settings.bEnabled && !Settings.bCounter) return;

        SDK::UWorld* World = SDK::UWorld::GetWorld();
        if (!World || !World->OwningGameInstance || World->OwningGameInstance->LocalPlayers.Num() <= 0 ||
            !World->OwningGameInstance->LocalPlayers[0]) return;
        SDK::APlayerController* PC = World->OwningGameInstance->LocalPlayers[0]->PlayerController;
        if (!PC || !PC->PlayerCameraManager) return;

        const SDK::FRotator Rotation = PC->PlayerCameraManager->GetCameraRotation();
        auto Camera = BoxMath::Camera::From(ToVec(PC->PlayerCameraManager->GetCameraLocation()), Rotation.Pitch, Rotation.Yaw, Rotation.Roll);

        if (Settings.bEnabled)
        {
            s_bFastProjection = Camera.Calibrate([PC](const BoxMath::Vec& Point, double& X, double& Y) {
                SDK::FVector2D Screen;
                if (!Renderer::GameWorldToScreen(PC, ToFVector(Point), Screen)) return false;
                X = Screen.X;
                Y = Screen.Y;
                return true;
            });
            Renderer::SetCamera(Camera);

            std::vector<CachedEntity*> OnScreen;
            for (CachedEntity& Entity : Entities)
            {
                if (GameData::IsAlive(Entity) && TryDrawEntity(Canvas, PC, Camera, Entity)) OnScreen.push_back(&Entity);
            }
            if (Settings.bWallColors) RefreshVisibility(PC, Camera, OnScreen);
        }
        if (Settings.bCounter) DrawCounter(Canvas, Camera, Entities);
    }

    bool IsProjectionFast()
    {
        return s_bFastProjection;
    }
}
