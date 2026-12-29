// HazardDemoDevCommands.cpp
// Developer console commands, not part of the step guides. They let the demo be tested from the
// editor's Cmd box without the keyboard, and log the numbers:
//   Hazard.TraceTest [X Y Z]   trace every station from the player camera (or from X Y Z) and log the result
//   Hazard.FlipVariants        the same as the V key
//   Hazard.Readout             log the observation panel text (step 2)
//   Hazard.TogglePause [0|1]   pause or resume observation (the Manual reason), like the P key (step 2)
//   Hazard.Rings               log each station's range and size ring radii (step 3)
//   Hazard.ProjectCheck        compare ProjectToViewport01 with the engine's own projection (step 3)
//   Hazard.Tablet ...          drive the inspection tablet in place of the mouse, and log its flags (step 5)
//   Hazard.PawnCall Fn [Args]  call a Blueprint function or custom event on the player pawn (step 5);
//                              Component.Fn calls it on one of the pawn's components (step 7)
//   Hazard.Aim ...             turn the view to a station, a point or a yaw/pitch, in place of the mouse (step 6)
//   Hazard.AutoCapture ...     capture at a fixed interval and classify each at once (step 6: pattern check)
//   Hazard.After Sec Command   run a console command later, so one -ExecCmds line can script a whole session
//   Hazard.MoveTo Id Metres    put the player that far in front of a station, facing it, in place of walking
// Compiled out of shipping builds. Delete this file to remove them; nothing else depends on it.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "InspectionTabletComponent.h"
#include "ObservationComponent.h"
#include "StationVisualsComponent.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/StringOutputDevice.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"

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

    static void TogglePause(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UObservationComponent* Observation = FindObservation(FindPlayWorld(GivenWorld));
        if (!Observation)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TogglePause: no Observation component on the player pawn (are you playing?)."));
            return;
        }
        // With 0 or 1, sets the Manual pause reason directly (step 5: other reasons may also be holding sampling paused).
        Observation->SetPaused(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Observation->IsPaused());
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.TogglePause: observation %s, %d samples kept"),
            Observation->IsPaused() ? TEXT("paused") : TEXT("running"), Observation->GetHistoryCount());
    }

    /** The first player's pawn in the playing world, or null. */
    static APawn* FindPawn(UWorld* World)
    {
        APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
        return PlayerController ? PlayerController->GetPawn() : nullptr;
    }

    /** Logs the tablet's state and every flag. */
    static void LogTabletStatus(const UInspectionTabletComponent* Tablet, const APawn* Pawn)
    {
        const UObservationComponent* Observation = Pawn->FindComponentByClass<UObservationComponent>();
        const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
        const ACharacter* Character = Cast<ACharacter>(Pawn);

        float RefusalTime = 0.f;
        const FString Refusal = Tablet->GetLastRefusal(RefusalTime);
        UE_LOG(LogHazardDemo, Display,
            TEXT("Hazard.Tablet status: raised %d, zoom %.0fx, look scale %.2f, FOV %.2f, walk %.0f, holding %d (%.2f), cooldown %.2f s, flags %d / %d, pending %d, submitted %d, last refusal \"%s\"; observation %s, %d samples"),
            Tablet->IsRaised() ? 1 : 0, Tablet->GetZoomFactor(), Tablet->GetLookScale(), Camera ? Camera->FieldOfView : -1.f,
            Character ? Character->GetCharacterMovement()->MaxWalkSpeed : -1.f,
            Tablet->IsHolding() ? 1 : 0, Tablet->GetHoldProgress(), Tablet->GetCooldownRemaining(), Tablet->GetFlagsUsed(), Tablet->GetBudget(),
            Tablet->GetPendingSlot(), Tablet->IsSubmitted() ? 1 : 0, *Refusal,
            Observation ? (Observation->IsPaused() ? TEXT("paused") : TEXT("running")) : TEXT("missing"),
            Observation ? Observation->GetHistoryCount() : -1);

        for (int32 Slot = 0; Slot < Tablet->GetFlagCount(); ++Slot)
        {
            FFlagRecord Flag;
            Tablet->GetFlag(Slot, Flag);
            FString Framing;
            for (const FFramingTerms& Terms : Flag.Framing)
            {
                Framing += FString::Printf(TEXT(" %s[F %.3f i %.2f v %.2f A %.4f size %.2f ctr %.3f ev %.2f%s]"), *Terms.StationId.ToString(),
                    Terms.Score, Terms.InFrame, Terms.Visible, Terms.AreaShare, Terms.SizeTerm, Terms.Centring, Terms.EvidenceSec,
                    Terms.bCandidate ? TEXT(" cand") : TEXT(""));
            }
            UE_LOG(LogHazardDemo, Display, TEXT("  slot %d: %s | hold %.2f -> %.2f, target %s%s, photo %s%s"), Slot,
                *Tablet->DescribeFlag(Slot).ToString(), Flag.HoldStartTime, Flag.Time, *Flag.TargetStation.ToString(),
                Flag.bAmbiguous ? TEXT(" (ambiguous)") : TEXT(""),
                Flag.Photo ? *FString::Printf(TEXT("%dx%d"), Flag.Photo->SizeX, Flag.Photo->SizeY) : TEXT("none"), *Framing);
        }
    }

    /**
     * Removes any open classification panel (WBP_Classify) and gives input back to the game,
     * as the panel's Confirm button does after a successful classification.
     */
    static void CloseClassifyPanels(UWorld* World)
    {
        for (TObjectIterator<UUserWidget> It; It; ++It)
        {
            if (!It->HasAnyFlags(RF_ClassDefaultObject) && It->GetWorld() == World && It->GetClass()->GetName().StartsWith(TEXT("WBP_Classify")))
            {
                It->RemoveFromParent();
            }
        }
        if (APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr)
        {
            PlayerController->SetInputMode(FInputModeGameOnly());
            PlayerController->SetShowMouseCursor(false);
        }
    }

    /** Turns the player's view so the camera looks at Target. */
    static bool AimAt(UWorld* World, const FVector& Target)
    {
        APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
        const UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
        if (!Camera)
        {
            return false;
        }
        PlayerController->SetControlRotation((Target - Camera->GetComponentLocation()).Rotation());
        return true;
    }

    /** The centre of a station's evidence box by ID, e.g. "A". */
    static bool StationCentre(UWorld* World, const FString& Id, FVector& OutCentre)
    {
        const UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
        if (Demo)
        {
            for (const UHazardEvidenceComponent* Station : Demo->GetStations())
            {
                if (Station->StationId.ToString().Equals(Id, ESearchCase::IgnoreCase))
                {
                    OutCentre = Station->GetComponentLocation();
                    return true;
                }
            }
        }
        return false;
    }

    /**
     * Hazard.Aim StationId | Hazard.Aim X Y Z | Hazard.Aim yaw Yaw Pitch
     * Turns the view, standing in for the mouse. The jump shows as one unsteady sample, like a fast flick.
     */
    static void Aim(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
        if (!PlayerController || Args.Num() == 0)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Aim: needs a playing world and a target (StationId, X Y Z, or yaw Yaw Pitch)."));
            return;
        }

        bool bOk = false;
        if (Args[0].Equals(TEXT("yaw"), ESearchCase::IgnoreCase) && Args.Num() >= 3)
        {
            PlayerController->SetControlRotation(FRotator(FCString::Atof(*Args[2]), FCString::Atof(*Args[1]), 0.f));
            bOk = true;
        }
        else if (Args.Num() >= 3)
        {
            bOk = AimAt(World, FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2])));
        }
        else
        {
            FVector Centre;
            bOk = StationCentre(World, Args[0], Centre) && AimAt(World, Centre);
        }

        const FRotator Now = PlayerController->GetControlRotation();
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Aim %s -> %s (yaw %.1f, pitch %.1f)"), *FString::Join(Args, TEXT(" ")),
            bOk ? TEXT("done") : TEXT("unknown target"), Now.Yaw, Now.Pitch);
    }

    /** State of one Hazard.AutoCapture run, advanced every frame by the core ticker. */
    struct FAutoCaptureRun
    {
        TWeakObjectPtr<UWorld> World;
        TWeakObjectPtr<UInspectionTabletComponent> Tablet;
        int32 Remaining = 0;
        float Interval = 2.5f;
        double NextTime = 0.0;
        int32 TypeIndex = 0;
        int32 ConsequenceIndex = 0;
        FString AimStation;   // aim here just before each hold (a snap shot); empty keeps the current view
        float AwayYaw = 0.f;  // with AimStation: look this way after each capture
    };

    /**
     * Hazard.AutoCapture Count IntervalSec TypeIndex ConsequenceIndex [AimStation AwayYaw]
     * Starts a steady hold every IntervalSec (raising the tablet first) and classifies each capture at once,
     * closing the panel. With AimStation, turns to that station just before each hold and to AwayYaw after each capture.
     */
    static void AutoCapture(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        APawn* Pawn = FindPawn(World);
        UInspectionTabletComponent* Tablet = Pawn ? Pawn->FindComponentByClass<UInspectionTabletComponent>() : nullptr;
        if (!Tablet || Args.Num() < 4)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.AutoCapture Count IntervalSec TypeIndex ConsequenceIndex [AimStation AwayYaw] (needs a playing pawn)."));
            return;
        }

        TSharedRef<FAutoCaptureRun> Run = MakeShared<FAutoCaptureRun>();
        Run->World = World;
        Run->Tablet = Tablet;
        Run->Remaining = FCString::Atoi(*Args[0]);
        Run->Interval = FCString::Atof(*Args[1]);
        Run->TypeIndex = FCString::Atoi(*Args[2]);
        Run->ConsequenceIndex = FCString::Atoi(*Args[3]);
        Run->AimStation = Args.Num() > 4 ? Args[4] : FString();
        Run->AwayYaw = Args.Num() > 5 ? FCString::Atof(*Args[5]) : 180.f;
        Run->NextTime = World->GetTimeSeconds();

        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run](float) -> bool
        {
            UWorld* W = Run->World.Get();
            UInspectionTabletComponent* T = Run->Tablet.Get();
            if (!W || !T)
            {
                return false;
            }

            // A capture is waiting: look away if asked, then answer and close the panel.
            if (T->GetPendingSlot() >= 0)
            {
                if (!Run->AimStation.IsEmpty())
                {
                    if (APlayerController* PlayerController = W->GetFirstPlayerController())
                    {
                        PlayerController->SetControlRotation(FRotator(0.f, Run->AwayYaw, 0.f));
                    }
                }
                T->Classify(Run->TypeIndex, Run->ConsequenceIndex);
                CloseClassifyPanels(W);
                return true;
            }

            if (T->IsHolding())
            {
                return true;
            }
            if (Run->Remaining <= 0)
            {
                UE_LOG(LogHazardDemo, Display, TEXT("Hazard.AutoCapture finished"));
                return false;
            }
            if (W->GetTimeSeconds() >= Run->NextTime)
            {
                FVector Centre;
                if (!Run->AimStation.IsEmpty() && StationCentre(W, Run->AimStation, Centre))
                {
                    AimAt(W, Centre);
                }
                T->SetTabletRaised(true);
                T->BeginHold();
                Run->NextTime += Run->Interval;
                --Run->Remaining;
            }
            return true;
        }));

        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.AutoCapture: %d captures every %.2f s, type %d, consequence %d%s"),
            Run->Remaining, Run->Interval, Run->TypeIndex, Run->ConsequenceIndex,
            Run->AimStation.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", snapping at %s"), *Run->AimStation));
    }

    static FAutoConsoleCommandWithWorldAndArgs AimCommand(
        TEXT("Hazard.Aim"),
        TEXT("Turns the view: Hazard.Aim StationId | Hazard.Aim X Y Z | Hazard.Aim yaw Yaw Pitch"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Aim));

    static FAutoConsoleCommandWithWorldAndArgs AutoCaptureCommand(
        TEXT("Hazard.AutoCapture"),
        TEXT("Captures at a fixed interval and classifies each at once: Hazard.AutoCapture Count IntervalSec TypeIndex ConsequenceIndex [AimStation AwayYaw]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AutoCapture));

    /**
     * Hazard.Tablet raise | lower | zoom +1/-1 | hold | release | classify Type Consequence | delete Slot | submit
     *               | menu Name 0/1 | photo Slot | status
     * Calls the inspection tablet directly, standing in for the mouse buttons and wheel.
     */
    static void DriveTablet(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        APawn* Pawn = FindPawn(World);
        UInspectionTabletComponent* Tablet = Pawn ? Pawn->FindComponentByClass<UInspectionTabletComponent>() : nullptr;
        if (!Tablet)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Tablet: no Inspection Tablet component on the player pawn (are you playing?)."));
            return;
        }

        const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("status"));
        auto IntArg = [&Args](int32 Index, int32 Default) { return Args.IsValidIndex(Index) ? FCString::Atoi(*Args[Index]) : Default; };

        if (Verb == TEXT("raise"))         { Tablet->SetTabletRaised(true); }
        else if (Verb == TEXT("lower"))    { Tablet->SetTabletRaised(false); }
        else if (Verb == TEXT("zoom"))     { Tablet->StepZoom(IntArg(1, 1)); }
        else if (Verb == TEXT("hold"))     { Tablet->BeginHold(); }
        else if (Verb == TEXT("release"))  { Tablet->EndHold(); }
        else if (Verb == TEXT("classify"))
        {
            const bool bOk = Tablet->Classify(IntArg(1, 0), IntArg(2, 0));
            if (bOk)
            {
                CloseClassifyPanels(World);
            }
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Tablet classify -> %s"), bOk ? TEXT("true") : TEXT("false"));
        }
        else if (Verb == TEXT("delete"))
        {
            const bool bOk = Tablet->DeleteFlag(IntArg(1, 0));
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Tablet delete -> %s"), bOk ? TEXT("true") : TEXT("false"));
        }
        else if (Verb == TEXT("submit"))
        {
            const bool bOk = Tablet->SubmitReport();
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Tablet submit -> %s"), bOk ? TEXT("true") : TEXT("false"));
        }
        else if (Verb == TEXT("menu") && Args.Num() >= 3)
        {
            Tablet->SetMenuOpen(FName(*Args[1]), IntArg(2, 1) != 0);
        }
        else if (Verb == TEXT("photo"))
        {
            // Saves a flag's photo as Saved/HazardDemo/Photo_<number>.png, to check what the capture recorded.
            const int32 Slot = IntArg(1, 0);
            UTextureRenderTarget2D* Photo = Tablet->GetFlagPhoto(Slot);
            if (!Photo)
            {
                UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Tablet photo: slot %d has no photo."), Slot);
                return;
            }
            const FString Dir = FPaths::ProjectSavedDir() / TEXT("HazardDemo");
            const FString Name = FString::Printf(TEXT("Photo_%d.png"), Slot + 1);
            UKismetRenderingLibrary::ExportRenderTarget(World, Photo, Dir, Name);
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.Tablet photo: slot %d saved to %s"), Slot, *FPaths::ConvertRelativePathToFull(Dir / Name));
        }
        else if (Verb != TEXT("status"))
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.Tablet: unknown action \"%s\"."), *Verb);
            return;
        }

        LogTabletStatus(Tablet, Pawn);
    }

    /**
     * Hazard.PawnCall FunctionName [Args...]
     * Calls a Blueprint function or custom event (no output) on the player pawn, e.g. the handler a key would run.
     * Component.Function calls it on the pawn's component of that name instead (step 7: Presenter.TogglePracticeMode).
     */
    static void PawnCall(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        APawn* Pawn = FindPawn(FindPlayWorld(GivenWorld));
        if (!Pawn || Args.Num() == 0)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.PawnCall: needs a function name and a playing pawn."));
            return;
        }

        UObject* Target = Pawn;
        TArray<FString> CallArgs = Args;
        FString ComponentName;
        FString FunctionName;
        if (Args[0].Split(TEXT("."), &ComponentName, &FunctionName))
        {
            Target = nullptr;
            for (UActorComponent* Component : Pawn->GetComponents())
            {
                if (Component && Component->GetName() == ComponentName)
                {
                    Target = Component;
                    break;
                }
            }
            if (!Target)
            {
                UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.PawnCall: %s has no component named %s."), *Pawn->GetName(), *ComponentName);
                return;
            }
            CallArgs[0] = FunctionName;
        }

        FStringOutputDevice Output;
        const bool bOk = Target->CallFunctionByNameWithArguments(*FString::Join(CallArgs, TEXT(" ")), Output, nullptr, /*bForceCallWithNonExec=*/ true);
        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.PawnCall %s on %s -> %s %s"), *Args[0], *Target->GetName(),
            bOk ? TEXT("called") : TEXT("not found"), *Output);
    }

    static FAutoConsoleCommandWithWorldAndArgs TabletCommand(
        TEXT("Hazard.Tablet"),
        TEXT("Drives the inspection tablet without the mouse. Usage: Hazard.Tablet raise|lower|zoom N|hold|release|classify T C|delete Slot|submit|menu Name 0/1|photo Slot|status"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DriveTablet));

    static FAutoConsoleCommandWithWorldAndArgs PawnCallCommand(
        TEXT("Hazard.PawnCall"),
        TEXT("Calls a Blueprint function or custom event on the player pawn. Usage: Hazard.PawnCall [Component.]FunctionName [Args...]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PawnCall));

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

    static FAutoConsoleCommandWithWorldAndArgs TogglePauseCommand(
        TEXT("Hazard.TogglePause"),
        TEXT("Pauses or resumes observation sampling (the Manual pause reason, like the P key). Usage: Hazard.TogglePause [0|1]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&TogglePause));

    static FAutoConsoleCommandWithWorldAndArgs TraceTestCommand(
        TEXT("Hazard.TraceTest"),
        TEXT("Traces every station from the player camera, or from X Y Z if given, and logs visible share and distance. Usage: Hazard.TraceTest [X Y Z]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&TraceTest));

    /**
     * Hazard.After Seconds Command [Args...]
     * Runs Command in the play world after Seconds of real time. -ExecCmds runs every command at once on the first
     * frame, so this is what lets a launch line script a session: aim, capture, submit, evaluate, export, quit.
     */
    static void After(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        if (Args.Num() < 2)
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.After: usage Hazard.After Seconds Command [Args...]"));
            return;
        }

        const float Delay = FMath::Max(0.f, FCString::Atof(*Args[0]));
        FString Command;
        for (int32 Index = 1; Index < Args.Num(); ++Index)
        {
            Command += (Index > 1 ? TEXT(" ") : TEXT("")) + Args[Index];
        }

        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float) -> bool
        {
            UWorld* World = FindPlayWorld(nullptr);
            UE_LOG(LogHazardDemo, Display, TEXT("Hazard.After: running \"%s\""), *Command);
            // Through the player controller when there is one, as typed in the console: viewport commands
            // such as HighResShot only work that way.
            APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
            if (PlayerController)
            {
                PlayerController->ConsoleCommand(Command, /*bWriteToLog=*/ true);
            }
            else if (GEngine)
            {
                GEngine->Exec(World, *Command);
            }
            return false; // once
        }), Delay);

        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.After: \"%s\" in %.1f s"), *Command, Delay);
    }

    /**
     * Hazard.MoveTo StationId Metres
     * Teleports the player to Metres from the station's centre (horizontally, on the side the player is on now,
     * at the player's own height) and turns the view onto it: stands in for walking up to a station.
     */
    static void MoveTo(const TArray<FString>& Args, UWorld* GivenWorld)
    {
        UWorld* World = FindPlayWorld(GivenWorld);
        APawn* Pawn = FindPawn(World);
        FVector Centre;
        if (!Pawn || Args.Num() < 2 || !StationCentre(World, Args[0], Centre))
        {
            UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.MoveTo: usage Hazard.MoveTo StationId Metres, while playing"));
            return;
        }

        const double DistanceCm = FMath::Max(0.5, FCString::Atod(*Args[1])) * 100.0;
        FVector Away = Pawn->GetActorLocation() - Centre;
        Away.Z = 0.0;
        if (!Away.Normalize())
        {
            Away = FVector::ForwardVector;
        }

        FVector Destination = Centre + Away * DistanceCm;
        Destination.Z = Pawn->GetActorLocation().Z;
        Pawn->TeleportTo(Destination, Pawn->GetActorRotation());
        AimAt(World, Centre);

        UE_LOG(LogHazardDemo, Display, TEXT("Hazard.MoveTo: %.1f m from station %s at %s"),
            FVector::Dist2D(Pawn->GetActorLocation(), Centre) / 100.0, *Args[0], *Pawn->GetActorLocation().ToCompactString());
    }

    static FAutoConsoleCommandWithWorldAndArgs MoveToCommand(
        TEXT("Hazard.MoveTo"),
        TEXT("Puts the player Metres in front of a station, facing it: Hazard.MoveTo StationId Metres"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MoveTo));

    static FAutoConsoleCommandWithWorldAndArgs AfterCommand(
        TEXT("Hazard.After"),
        TEXT("Runs a console command after a delay: Hazard.After Seconds Command [Args...]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&After));

    static FAutoConsoleCommandWithWorld FlipVariantsCommand(
        TEXT("Hazard.FlipVariants"),
        TEXT("Flips every station between its hazardous and safe version, the same as the V key."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&FlipVariants));
}

#endif // !UE_BUILD_SHIPPING
