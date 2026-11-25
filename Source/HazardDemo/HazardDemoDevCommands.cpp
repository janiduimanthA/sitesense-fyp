// HazardDemoDevCommands.cpp
// Developer console commands, not part of the step guides. They let the demo be tested from the
// editor's Cmd box without the keyboard, and log the numbers:
//   Hazard.TraceTest [X Y Z]   trace every station from the player camera (or from X Y Z) and log the result
//   Hazard.FlipVariants        the same as the V key
//   Hazard.Readout             log the observation panel text (step 2)
//   Hazard.TogglePause         pause or resume observation, the same as the P key (step 2)
//   Hazard.Rings               log each station's range and size ring radii (step 3)
//   Hazard.ProjectCheck        compare ProjectToViewport01 with the engine's own projection (step 3)
// Compiled out of shipping builds. Delete this file to remove them; nothing else depends on it.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "ObservationComponent.h"
#include "StationVisualsComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace HazardDemoDevCommands
{
    /** The playing world: the one the command came from if it is playing, otherwise the first PIE or game world. */
    static UWorld* FindPlayWorld(UWorld* GivenWorld)
    {
        if (GivenWorld && (GivenWorld->WorldType == EWorldType::PIE || GivenWorld->WorldType == EWorldType::Game))
        {
            return GivenWorld;
        }
        if (GEngine)
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.World() && (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game))
                {
                    return Context.World();
                }
            }
        }
        return nullptr;
    }

    static void TraceTest(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
        if (!Demo)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TraceTest only works while playing (Play In Editor or a game build)."));
            return;
        }

        APlayerController* PlayerController = World->GetFirstPlayerController();
        APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;

        FVector Eye;
        if (Args.Num() >= 3)
        {
            Eye = FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
        }
        else if (Pawn)
        {
            // The camera the player renders from, as every measure must use.
            const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
            Eye = Camera ? Camera->GetComponentLocation() : Pawn->GetPawnViewLocation();
        }
        else
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TraceTest: no player pawn; pass an eye position: Hazard.TraceTest X Y Z"));
            return;
        }

        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.TraceTest from eye (%.0f, %.0f, %.0f)"), Eye.X, Eye.Y, Eye.Z);

        for (UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            const FSightTestResult R = UHazardSightLibrary::TraceStation(World, Station, Eye, Pawn, /*bDrawDebug=*/ false);
            UE_LOG(LogHazardDemo, Display, TEXT("  Station %s (%s): visible %d / %d = %.2f, distance %.1f m"),
                *Station->StationId.ToString(),
                *UEnum::GetDisplayValueAsText(Station->Variant).ToString(),
                R.Clear, R.Total, R.VisibleShare, R.DistanceCm / 100.f);
        }
    }

    static void FlipVariants(UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
        if (!Demo)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.FlipVariants only works while playing (Play In Editor or a game build)."));
            return;
        }

        UHazardSightLibrary::FlipAllVariants(World);

        for (const UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.FlipVariants: Station %s is now %s"),
                *Station->StationId.ToString(), *UEnum::GetDisplayValueAsText(Station->Variant).ToString());
        }
    }

    /** The Observation component on the first player's pawn, or null. */
    static UObservationComponent* FindObservation(UWorld* World)
    {
        APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
        return Pawn ? Pawn->FindComponentByClass<UObservationComponent>() : nullptr;
    }

    static void Readout(UWorld* GivenWorld)
    {
        UObservationComponent* Observation = FindObservation(FindPlayWorld(GivenWorld));
        if (!Observation)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Readout: no Observation component on the player pawn (are you playing?)."));
            return;
        }
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Readout\n%s"), *Observation->BuildReadout().ToString());
    }

    static void TogglePause(UWorld* GivenWorld)
    {
        UObservationComponent* Observation = FindObservation(FindPlayWorld(GivenWorld));
        if (!Observation)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TogglePause: no Observation component on the player pawn (are you playing?)."));
            return;
        }
        Observation->SetPaused(!Observation->IsPaused());
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.TogglePause: observation %s, %d samples kept"),
            Observation->IsPaused() ? TEXT("paused") : TEXT("running"), Observation->GetHistoryCount());
    }

    static void Rings(UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
        if (!Demo)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Rings only works while playing."));
            return;
        }
        for (const UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            const UStationVisualsComponent* Visuals = Station->GetOwner() ? Station->GetOwner()->FindComponentByClass<UStationVisualsComponent>() : nullptr;
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Rings: Station %s range ring %.1f cm, size ring %.1f cm"),
                *Station->StationId.ToString(),
                Visuals ? Visuals->GetRangeRingRadius() : -1.f,
                Visuals ? Visuals->GetSizeRingRadius() : -1.f);
        }
    }

    static void ProjectCheck(UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
        APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
        UObservationComponent* Observation = FindObservation(World);
        if (!Demo || !PlayerController || !Observation || !Observation->Camera)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.ProjectCheck only works while playing."));
            return;
        }

        int32 SizeX = 0, SizeY = 0;
        PlayerController->GetViewportSize(SizeX, SizeY);
        if (SizeX <= 0 || SizeY <= 0)
        {
            return;
        }

        const UCameraComponent* Camera = Observation->Camera;
        const double Aspect = static_cast<double>(SizeX) / SizeY;
        const double TanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Camera->FieldOfView) * 0.5));
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.ProjectCheck: viewport %d x %d (aspect %.3f), camera FOV %.1f"), SizeX, SizeY, Aspect, Camera->FieldOfView);

        for (const UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            TArray<FVector> Points;
            Station->GetCorners(Points);
            Points.Add(Station->GetComponentLocation());

            double MaxDiff = 0.0;
            int32 Compared = 0;
            for (const FVector& Point : Points)
            {
                FVector2D Guide;
                FVector2D EnginePx;
                const bool bGuide = UHazardSightLibrary::ProjectToViewport01(Camera->GetComponentLocation(), Camera->GetComponentQuat(), TanH, Aspect, Point, Guide);
                const bool bEngine = PlayerController->ProjectWorldLocationToScreen(Point, EnginePx, /*bPlayerViewportRelative=*/ true);
                if (bGuide && bEngine)
                {
                    const FVector2D Engine(EnginePx.X / SizeX, EnginePx.Y / SizeY);
                    MaxDiff = FMath::Max(MaxDiff, FVector2D::Distance(Guide, Engine));
                    ++Compared;
                }
            }

            FVector2D CentreGuide, CentrePx;
            UHazardSightLibrary::ProjectToViewport01(Camera->GetComponentLocation(), Camera->GetComponentQuat(), TanH, Aspect, Points.Last(), CentreGuide);
            PlayerController->ProjectWorldLocationToScreen(Points.Last(), CentrePx, true);
            UE_LOG(LogHazardDemo, Display, TEXT("  Station %s centre: guide (%.4f, %.4f) engine (%.4f, %.4f); %d points compared, largest gap %.4f of the screen"),
                *Station->StationId.ToString(), CentreGuide.X, CentreGuide.Y, CentrePx.X / SizeX, CentrePx.Y / SizeY, Compared, MaxDiff);
        }
    }

    static FAutoConsoleCommandWithWorld ProjectCheckCommand(
        TEXT("Hazard.ProjectCheck"),
        TEXT("Compares the demo's projection (ProjectToViewport01) with the engine's ProjectWorldLocationToScreen for every box corner."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&ProjectCheck));

    static FAutoConsoleCommandWithWorld RingsCommand(
        TEXT("Hazard.Rings"),
        TEXT("Logs each station's range and size ring radii, as last drawn."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&Rings));

    static FAutoConsoleCommandWithWorld ReadoutCommand(
        TEXT("Hazard.Readout"),
        TEXT("Logs the observation panel text for the player pawn."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&Readout));

    static FAutoConsoleCommandWithWorld TogglePauseCommand(
        TEXT("Hazard.TogglePause"),
        TEXT("Pauses or resumes observation sampling, the same as the P key."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&TogglePause));

    static FAutoConsoleCommandWithWorldAndArgs TraceTestCommand(
        TEXT("Hazard.TraceTest"),
        TEXT("Traces every station from the player camera, or from X Y Z if given, and logs visible share and distance. Usage: Hazard.TraceTest [X Y Z]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&TraceTest));

    static FAutoConsoleCommandWithWorld FlipVariantsCommand(
        TEXT("Hazard.FlipVariants"),
        TEXT("Flips every station between its hazardous and safe version, the same as the V key."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&FlipVariants));
}

#endif // !UE_BUILD_SHIPPING
