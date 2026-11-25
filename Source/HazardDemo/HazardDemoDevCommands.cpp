// HazardDemoDevCommands.cpp
// Developer console commands, not part of the step guides. They let the demo be tested from the
// editor's Cmd box without the keyboard, and log the numbers:
//   Hazard.TraceTest [X Y Z]   trace every station from the player camera (or from X Y Z) and log the result
//   Hazard.FlipVariants        the same as the V key
// Compiled out of shipping builds. Delete this file to remove them; nothing else depends on it.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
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
