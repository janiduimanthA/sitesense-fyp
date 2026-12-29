// PresenterComponent.cpp

#include "PresenterComponent.h"
#include "DemoSettingsSubsystem.h"
#include "DetectionEvaluator.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightChannel.h"
#include "HazardSightLibrary.h"
#include "InspectionTabletComponent.h"
#include "ObservationComponent.h"
#include "ScoringComponent.h"
#include "SessionExportComponent.h"
#include "MLGraderComponent.h"
#include "SettingsPanelWidget.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/DateTime.h"
#include "UObject/UObjectGlobals.h"

namespace
{
    const FLinearColor GRayClear(0.10f, 0.85f, 0.30f);
    const FLinearColor GRayBlocked(0.95f, 0.20f, 0.15f);
    const FLinearColor GRayToBlocker(0.55f, 0.55f, 0.55f);
    const FLinearColor GCone(0.30f, 0.85f, 1.00f);
    const FLinearColor GFrustum(1.f, 1.f, 1.f, 0.7f);

    double PresenterViewportAspect()
    {
        if (GEngine && GEngine->GameViewport)
        {
            FVector2D Size;
            GEngine->GameViewport->GetViewportSize(Size);
            if (Size.Y > 0.0)
            {
                return Size.X / Size.Y;
            }
        }
        return 16.0 / 9.0;
    }
}

UPresenterComponent::UPresenterComponent()
{
    PrimaryComponentTick.bCanEverTick = true;

    // After the player controller has applied this frame's input, and before the observation component samples
    // (TG_PostUpdateWork), so in observer view the player's camera is turned before it is measured.
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

APlayerController* UPresenterComponent::GetPC() const
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    return Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
}

UDemoSettingsSubsystem* UPresenterComponent::GetDemo() const
{
    UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

void UPresenterComponent::Log(EDemoLogCategory Category, const FString& Message) const
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->AddLog(Category, Message);
    }
}

void UPresenterComponent::SetStatus(const FString& Message)
{
    if (SettingsPanel)
    {
        SettingsPanel->SetStatus(Message);
    }
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void UPresenterComponent::BeginPlay()
{
    Super::BeginPlay();

    // Key guard: nothing is polled until a frame after the level has loaded (see UpdateLevelReady).
    bLevelReady = false;
    bLevelLoaded = false;
    PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UPresenterComponent::HandlePostLoadMap);

    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    Observation = Owner->FindComponentByClass<UObservationComponent>();
    Tablet = Owner->FindComponentByClass<UInspectionTabletComponent>();
    Scoring = Owner->FindComponentByClass<UScoringComponent>();

    // Session export for offline analysis. Added here when the pawn Blueprint has none, so no asset change is needed;
    // add one in the Blueprint instead to set a default participant or room.
    Exporter = Owner->FindComponentByClass<USessionExportComponent>();
    if (!Exporter.IsValid())
    {
        USessionExportComponent* NewExporter = NewObject<USessionExportComponent>(Owner, TEXT("SessionExport"));
        NewExporter->RegisterComponent();
        Exporter = NewExporter;
    }

    // ML grade in the result panel (after the exporter: it listens for the submit export).
    MLGrader = Owner->FindComponentByClass<UMLGraderComponent>();
    if (!MLGrader.IsValid())
    {
        UMLGraderComponent* NewGrader = NewObject<UMLGraderComponent>(Owner, TEXT("MLGrader"));
        NewGrader->RegisterComponent();
        MLGrader = NewGrader;
    }

    // The camera the player is measured from: the observation component's, so all three agree.
    UCameraComponent* Camera = Observation.IsValid() ? Observation->Camera.Get() : nullptr;
    if (!Camera)
    {
        Camera = Owner->FindComponentByClass<UCameraComponent>();
    }
    PlayerCamera = Camera;

    // Observer-view geometry: our own line batcher, hidden from every scene capture (inset and tablet photos).
    GeometryLines = NewObject<ULineBatchComponent>(Owner, TEXT("PresenterGeometryLines"));
    GeometryLines->SetHiddenInSceneCapture(true);
    GeometryLines->RegisterComponent();

    // The inset camera: rides on the player's camera and renders only while observer view is on.
    InsetCapture = NewObject<USceneCaptureComponent2D>(Owner, TEXT("PresenterInsetCapture"));
    InsetCapture->bCaptureEveryFrame = false;
    InsetCapture->bCaptureOnMovement = false;
    InsetCapture->bAlwaysPersistRenderingState = true;
    InsetCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    InsetCapture->SetupAttachment(Camera ? static_cast<USceneComponent*>(Camera) : Owner->GetRootComponent());
    InsetCapture->RegisterComponent();

    if (!Camera)
    {
        UE_LOG(LogTemp, Warning, TEXT("PresenterComponent on %s found no camera; observer view will have no inset."), *GetNameSafe(Owner));
    }
}

void UPresenterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
    PostLoadMapHandle.Reset();

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(ResumeTimer);
    }
    if (ObserverCamera)
    {
        ObserverCamera->Destroy();
        ObserverCamera = nullptr;
    }
    if (SettingsPanel)
    {
        SettingsPanel->RemoveFromParent();
    }
    if (RescorePanel)
    {
        RescorePanel->RemoveFromParent();
    }
    Super::EndPlay(EndPlayReason);
}

void UPresenterComponent::RemoveEngineDebugKeys(APlayerController* PC)
{
    if (!PC || !PC->PlayerInput)
    {
        return;
    }

    const TArray<FKey> Ours = GetPresenterKeys();
    const int32 Removed = PC->PlayerInput->DebugExecBindings.RemoveAll([&Ours](const FKeyBind& Bind)
    {
        // Only plain presses: Ctrl+Tab (switch PIE window) and other modified bindings stay.
        return Ours.Contains(Bind.Key) && !Bind.Control && !Bind.Alt && !Bind.Cmd;
    });

    if (Removed > 0)
    {
        Log(EDemoLogCategory::Session, FString::Printf(TEXT("Presenter keys ready (%d engine debug key binding(s) disabled for this session)"), Removed));
    }
}

TArray<FKey> UPresenterComponent::GetPresenterKeys() const
{
    return { SettingsKey, StudentViewKey, ObserverViewKey, PracticeKey, ResetKey, ShuffleKey, SubmitKey };
}

void UPresenterComponent::HandlePostLoadMap(UWorld* LoadedWorld)
{
    if (LoadedWorld && LoadedWorld == GetWorld())
    {
        bLevelLoaded = true;
    }
}

void UPresenterComponent::UpdateLevelReady(APlayerController* PC)
{
    // Presses seen on this tick were made while the level was loading (or on the very frame it finished): drop them.
    for (const FKey& Key : GetPresenterKeys())
    {
        if (Key.IsValid() && PC->WasInputKeyJustPressed(Key))
        {
            Log(EDemoLogCategory::Session, FString::Printf(TEXT("Ignored %s: pressed while the level was loading"), *Key.GetDisplayName().ToString()));
        }
    }

    if (!bLevelLoaded)
    {
        // PostLoadMapWithWorld never reached us (it fired before BeginPlay bound it, or this play path doesn't broadcast it).
        // A tick means loading has returned, so treat this tick as the first after the load and drop its presses.
        bLevelLoaded = true;
        return;
    }

    bLevelReady = true;
    Log(EDemoLogCategory::Session, TEXT("Presenter keys enabled (level loaded)"));

    // -StudentView on the command line (used by the website's Play page) starts the session with measurement hidden.
    if (FParse::Param(FCommandLine::Get(), TEXT("StudentView")))
    {
        SetStudentView(true);
    }
}

void UPresenterComponent::RecordStart(APlayerController* PC)
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || !PC)
    {
        return;
    }
    StartLocation = Pawn->GetActorLocation();
    StartRotation = Pawn->GetActorRotation();
    StartControlRotation = PC->GetControlRotation();
    bHasStart = true;
}

// ---------------------------------------------------------------------------
// Every frame
// ---------------------------------------------------------------------------

void UPresenterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (APlayerController* PC = GetPC())
    {
        if (!bKeysCleaned && PC->PlayerInput)
        {
            if (bRemoveEngineDebugKeys)
            {
                RemoveEngineDebugKeys(PC);
            }
            bKeysCleaned = true;
        }
        if (!bHasStart)
        {
            RecordStart(PC);
        }
        if (bLevelReady)
        {
            PollKeys(PC);
        }
        else
        {
            UpdateLevelReady(PC);
        }
    }

    if (bObserver)
    {
        UpdateObserver(DeltaTime);
    }
}

void UPresenterComponent::PollKeys(APlayerController* PC)
{
    if (!bEnableKeys || !PC)
    {
        return;
    }

    auto Pressed = [PC](const FKey& Key) { return Key.IsValid() && PC->WasInputKeyJustPressed(Key); };

    if (Pressed(SettingsKey))
    {
        ToggleSettingsPanel();
    }
    if (Pressed(StudentViewKey))
    {
        ToggleStudentView();
    }
    if (Pressed(ObserverViewKey))
    {
        ToggleObserverView();
    }
    if (Pressed(PracticeKey))
    {
        TogglePracticeMode();
    }
    if (Pressed(ResetKey))
    {
        ResetSessionWithNote(FString::Printf(TEXT("%s key"), *ResetKey.GetDisplayName().ToString()));
    }
    if (Pressed(ShuffleKey))
    {
        Shuffle(/*bVariants=*/ true, /*bPositions=*/ true, -1);
    }
    if (Pressed(SubmitKey))
    {
        SubmitReport();
    }

    // Observer view: the wheel moves the camera in and out.
    if (bObserver)
    {
        if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
        {
            OrbitDistance *= 0.88f;
        }
        if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
        {
            OrbitDistance /= 0.88f;
        }
        OrbitDistance = FMath::Clamp(OrbitDistance, OrbitMinDistanceCm, OrbitMaxDistanceCm);
    }
}

// ---------------------------------------------------------------------------
// Settings panel, student view, practice, submit
// ---------------------------------------------------------------------------

void UPresenterComponent::SetSamplingPaused(FName Reason, bool bPaused)
{
    if (UInspectionTabletComponent* T = Tablet.Get())
    {
        T->SetMenuOpen(Reason, bPaused); // also cancels a hold in progress
    }
    else if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->SetPauseReason(Reason, bPaused);
    }
}

void UPresenterComponent::SetSettingsPanelOpen(bool bOpen)
{
    APlayerController* PC = GetPC();
    if (!PC || bOpen == bSettingsOpen)
    {
        return;
    }

    if (bOpen)
    {
        if (!SettingsPanel)
        {
            SettingsPanel = CreateWidget<USettingsPanelWidget>(PC, USettingsPanelWidget::StaticClass());
            SettingsPanel->SetPresenter(this);
        }
        SettingsPanel->AddToViewport(20);
        UWidgetBlueprintLibrary::SetInputMode_GameAndUIEx(PC, SettingsPanel.Get(), EMouseLockMode::DoNotLock, /*bHideCursorDuringCapture=*/ false);
        PC->SetShowMouseCursor(true);
        if (bPauseSamplingInSettings)
        {
            SetSamplingPaused(TEXT("Settings"), true);
        }
    }
    else
    {
        if (SettingsPanel)
        {
            SettingsPanel->RemoveFromParent();
        }
        HideRescore();
        UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
        PC->SetShowMouseCursor(false);
        SetSamplingPaused(TEXT("Settings"), false);
    }

    bSettingsOpen = bOpen;
}

bool UPresenterComponent::IsStudentView() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    return Demo && !Demo->GetShowVisuals();
}

void UPresenterComponent::SetStudentView(bool bStudent)
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo || bStudent == IsStudentView())
    {
        return;
    }
    Log(EDemoLogCategory::Session, bStudent ? TEXT("Student view: measurement hidden") : TEXT("Presenter view: measurement shown"));
    Demo->SetShowVisuals(!bStudent);
    OnModeChanged.Broadcast();
}

void UPresenterComponent::TogglePracticeMode()
{
    if (UScoringComponent* S = Scoring.Get())
    {
        S->SetPracticeMode(!S->bPracticeMode); // logs itself
        OnModeChanged.Broadcast();
    }
}

bool UPresenterComponent::SubmitReport()
{
    UInspectionTabletComponent* T = Tablet.Get();
    if (!T || T->IsSubmitted() || T->GetPendingSlot() >= 0)
    {
        return false;
    }
    if (T->IsRaised())
    {
        T->SetTabletRaised(false);
    }
    return T->SubmitReport();
}

// ---------------------------------------------------------------------------
// Reset and shuffle
// ---------------------------------------------------------------------------

void UPresenterComponent::ResetSessionWithNote(const FString& Note)
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    UInspectionTabletComponent* T = Tablet.Get();
    UScoringComponent* S = Scoring.Get();
    UObservationComponent* Obs = Observation.Get();

    // 1. Keep what the session produced.
    FString SavedLog;
    FString SavedEval;
    FString SavedExport;
    USessionExportComponent* E = Exporter.Get();
    if (E && E->bExportOnReset)
    {
        SavedExport = E->ExportSession(TEXT("reset"));
    }
    if (bAutoSaveOnReset && Demo)
    {
        SavedLog = Demo->SaveLogCsv();
        if (S && S->HasFinalResult())
        {
            SavedEval = S->SaveEvaluationText();
        }
    }

    // 2. Clear, in an order where nothing refers to what was already cleared.
    HideRescore();
    bHasRescore = false;
    SetSamplingPaused(TEXT("Reset"), true);
    CloseReportPanels();
    if (T)
    {
        if (T->IsRaised())
        {
            T->SetTabletRaised(false);
        }
        T->ResetFlags();
    }
    if (S)
    {
        S->ClearResults();
    }
    if (Obs)
    {
        Obs->ClearHistory();
    }
    if (Demo)
    {
        Demo->ClearLog();
    }

    // 3. The new session's first lines make its log self-contained.
    ++SessionNumber;
    Log(EDemoLogCategory::Session, FString::Printf(TEXT("Session %d started%s"), SessionNumber,
        Note.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *Note)));
    if (!SavedLog.IsEmpty())
    {
        Log(EDemoLogCategory::Session, FString::Printf(TEXT("Previous session's log saved to %s"), *SavedLog));
    }
    if (!SavedEval.IsEmpty())
    {
        Log(EDemoLogCategory::Session, FString::Printf(TEXT("Previous session's evaluation saved to %s"), *SavedEval));
    }
    if (!SavedExport.IsEmpty())
    {
        Log(EDemoLogCategory::Session, FString::Printf(TEXT("Previous session's export saved to %s"), *SavedExport));
    }
    if (E)
    {
        E->BeginSession();
    }
    if (UMLGraderComponent* G = MLGrader.Get())
    {
        G->Clear();
    }
    if (Demo)
    {
        Log(EDemoLogCategory::Settings, FString::Printf(TEXT("Settings: %s"), *Demo->DescribeSettingsShort()));
    }
    LogStations();

    // 4. Back to the start, and sample again once the teleport has settled.
    if (bReturnPlayerToStart)
    {
        ReturnPlayerToStart();
    }
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(ResumeTimer, this, &UPresenterComponent::ResumeAfterReset, FMath::Max(ResumeDelaySec, 0.01f), false);
    }

    SetStatus(FString::Printf(TEXT("Session %d started.%s"), SessionNumber,
        SavedLog.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" Previous log saved to %s"), *SavedLog)));
    OnSessionReset.Broadcast();
}

void UPresenterComponent::CloseReportPanels()
{
    // Both are Blueprint widgets that the player's Blueprint opens, so find them by class name.
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Widgets, UUserWidget::StaticClass(), /*TopLevelOnly=*/ true);
    bool bClosed = false;
    for (UUserWidget* Widget : Widgets)
    {
        const FString ClassName = Widget->GetClass()->GetName();
        if (ClassName.StartsWith(TEXT("WBP_Summary_C")) || ClassName.StartsWith(TEXT("WBP_Classify_C")))
        {
            Widget->RemoveFromParent();
            bClosed = true;
        }
    }

    // Left active, this pause would keep the whole next session from being recorded.
    SetSamplingPaused(TEXT("Summary"), false);

    APlayerController* PC = GetPC();
    if (bClosed && PC && !bSettingsOpen)
    {
        UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
        PC->SetShowMouseCursor(false);
    }
}

void UPresenterComponent::ResumeAfterReset()
{
    SetSamplingPaused(TEXT("Reset"), false);
}

void UPresenterComponent::ReturnPlayerToStart()
{
    APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || !bHasStart)
    {
        return;
    }

    Pawn->SetActorLocationAndRotation(StartLocation, StartRotation, /*bSweep=*/ false, nullptr, ETeleportType::TeleportPhysics);
    if (ACharacter* Character = Cast<ACharacter>(Pawn))
    {
        if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
        {
            Movement->StopMovementImmediately();
        }
    }
    if (APlayerController* PC = GetPC())
    {
        PC->SetControlRotation(StartControlRotation);
    }
}

TArray<AActor*> UPresenterComponent::GatherSpots() const
{
    TArray<AActor*> Spots;
    if (UWorld* World = GetWorld())
    {
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            if (It->ActorHasTag(StationSpotTag))
            {
                Spots.Add(*It);
            }
        }
    }

    // A fixed order (by X, then Y) so a seed always maps to the same spots, and spot numbers mean something.
    Spots.Sort([](const AActor& L, const AActor& R)
    {
        const FVector A = L.GetActorLocation();
        const FVector B = R.GetActorLocation();
        return !FMath::IsNearlyEqual(A.X, B.X, 1.0) ? A.X < B.X : A.Y < B.Y;
    });
    return Spots;
}

int32 UPresenterComponent::SpotNumberOf(const AActor* StationActor, const TArray<AActor*>& Spots) const
{
    if (!StationActor)
    {
        return 0;
    }
    for (int32 Index = 0; Index < Spots.Num(); ++Index)
    {
        if (FVector::Dist2D(Spots[Index]->GetActorLocation(), StationActor->GetActorLocation()) < 60.0)
        {
            return Index + 1;
        }
    }
    return 0;
}

void UPresenterComponent::LogStations()
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }
    const TArray<AActor*> Spots = GatherSpots();
    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const int32 Spot = SpotNumberOf(Station->GetOwner(), Spots);
        Log(EDemoLogCategory::Session, FString::Printf(TEXT("Station %s is %s%s"), *Station->StationId.ToString(),
            *UEnum::GetDisplayValueAsText(Station->Variant).ToString(),
            Spot > 0 ? *FString::Printf(TEXT(", at spot %d"), Spot) : TEXT("")));
    }
}

int32 UPresenterComponent::Shuffle(bool bVariants, bool bPositions, int32 Seed)
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo || (!bVariants && !bPositions))
    {
        return -1;
    }

    if (Seed < 0)
    {
        // Five digits: easy to read out and type back in.
        // Deviation from the guide: ticks divided down to milliseconds first. FDateTime::Now() only has millisecond
        // resolution (ticks are multiples of 10000), so Ticks % 90000 gave just nine seeds, 10000, 20000 ... 90000.
        Seed = 10000 + static_cast<int32>((FDateTime::Now().GetTicks() / ETimespan::TicksPerMillisecond) % 90000);
    }
    FRandomStream Stream(Seed);

    const TArray<UHazardEvidenceComponent*> Stations = Demo->GetStations(); // sorted by Id, so the draw is repeatable

    auto ShuffledIndices = [&Stream](int32 Count)
    {
        TArray<int32> Order;
        for (int32 Index = 0; Index < Count; ++Index)
        {
            Order.Add(Index);
        }
        for (int32 Index = Count - 1; Index > 0; --Index)
        {
            Order.Swap(Index, Stream.RandRange(0, Index)); // Fisher-Yates
        }
        return Order;
    };

    // Variants: the same number of hazardous stations, drawn afresh.
    if (bVariants && Stations.Num() > 0)
    {
        int32 Hazardous = 0;
        for (const UHazardEvidenceComponent* Station : Stations)
        {
            Hazardous += Station->Variant == EHazardVariant::Hazardous ? 1 : 0;
        }
        const TArray<int32> Order = ShuffledIndices(Stations.Num());
        for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
        {
            Stations[Order[Rank]]->SetVariant(Rank < Hazardous ? EHazardVariant::Hazardous : EHazardVariant::Safe);
        }
    }

    // Positions: each station to a different spot; height kept, yaw taken from the spot.
    FString PositionNote;
    if (bPositions)
    {
        const TArray<AActor*> Spots = GatherSpots();
        if (Spots.Num() < Stations.Num())
        {
            PositionNote = FString::Printf(TEXT("; positions unchanged: %d spot(s) tagged %s for %d stations"),
                Spots.Num(), *StationSpotTag.ToString(), Stations.Num());
        }
        else
        {
            const TArray<int32> Order = ShuffledIndices(Spots.Num());
            for (int32 Index = 0; Index < Stations.Num(); ++Index)
            {
                AActor* StationActor = Stations[Index]->GetOwner();
                const AActor* Spot = Spots[Order[Index]];
                if (!StationActor)
                {
                    continue;
                }

                // Stations are often Static; they must be Movable to be moved while playing.
                TInlineComponentArray<USceneComponent*> Parts(StationActor);
                for (USceneComponent* Part : Parts)
                {
                    if (Part && Part->Mobility != EComponentMobility::Movable)
                    {
                        Part->SetMobility(EComponentMobility::Movable);
                    }
                }

                FVector Location = Spot->GetActorLocation();
                Location.Z = StationActor->GetActorLocation().Z;
                StationActor->SetActorLocationAndRotation(Location, FRotator(0.0, Spot->GetActorRotation().Yaw, 0.0),
                    /*bSweep=*/ false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
    }

    const TCHAR* What = bVariants && bPositions ? TEXT("variants and positions") : (bVariants ? TEXT("variants") : TEXT("positions"));
    const FString Mode = bVariants && bPositions ? TEXT("both") : (bVariants ? TEXT("variants") : TEXT("positions"));
    ResetSessionWithNote(FString::Printf(TEXT("shuffled %s with seed %d; hd.Shuffle %d %s repeats it%s"), What, Seed, Seed, *Mode, *PositionNote));
    SetStatus(FString::Printf(TEXT("Shuffled %s with seed %d. hd.Shuffle %d %s repeats it%s"), What, Seed, Seed, *Mode, *PositionNote));
    return Seed;
}

// ---------------------------------------------------------------------------
// Rescore
// ---------------------------------------------------------------------------

void UPresenterComponent::Rescore()
{
    UScoringComponent* S = Scoring.Get();
    APlayerController* PC = GetPC();
    if (!S)
    {
        SetStatus(TEXT("Rescore needs the Scoring component on the character"));
        return;
    }

    // Before: what the session already has. After: the same records judged under the settings now.
    const FEvaluationResult After = S->EvaluateNow();
    RescoreResult = FRescoreComparison::Build(S->GetLatestResult(), S->HasFinalResult(), After);
    bHasRescore = true;

    const FRescoreComparison& C = RescoreResult;
    Log(EDemoLogCategory::Eval, FString::Printf(TEXT("Rescore: %s -> %s; %d flag(s) and %d station(s) changed"),
        C.bHasBefore ? *C.BeforeLabel : TEXT("(no earlier result)"), *C.AfterLabel, C.ChangedFlags, C.ChangedStations));
    for (const FRescoreFlagRow& Row : C.Flags)
    {
        if (Row.bChanged)
        {
            Log(EDemoLogCategory::Eval, FString::Printf(TEXT("Rescore flag %d: %s -> %s (%s)"), Row.Number,
                *FDetectionEvaluator::OutcomeName(Row.Before), *FDetectionEvaluator::OutcomeName(Row.After), *Row.Why));
        }
    }
    Log(EDemoLogCategory::Eval, FString::Printf(TEXT("Rescore grade %s -> %.1f of %.1f; d' %s -> %.2f"),
        C.bHasBefore ? *FString::Printf(TEXT("%.1f"), C.Before.Grade) : TEXT("-"), C.After.Grade, C.After.MaxGrade,
        C.bHasBefore ? *FString::Printf(TEXT("%.2f"), C.Before.DPrime) : TEXT("-"), C.After.DPrime));

    if (PC)
    {
        if (!RescorePanel)
        {
            RescorePanel = CreateWidget<URescorePanelWidget>(PC, URescorePanelWidget::StaticClass());
        }
        RescorePanel->SetComparison(RescoreResult);
        if (!bRescoreShown)
        {
            RescorePanel->AddToViewport(15);
            bRescoreShown = true;
        }
    }

    SetStatus(FString::Printf(TEXT("Rescored under %s: %d flag(s) changed. The submitted result is unchanged."), *C.AfterLabel, C.ChangedFlags));
}

void UPresenterComponent::HideRescore()
{
    if (RescorePanel && bRescoreShown)
    {
        RescorePanel->RemoveFromParent();
    }
    bRescoreShown = false;
}

// ---------------------------------------------------------------------------
// Observer view
// ---------------------------------------------------------------------------

UTextureRenderTarget2D* UPresenterComponent::GetInsetTexture() const
{
    return bObserver ? InsetTarget.Get() : nullptr;
}

void UPresenterComponent::EnsureInsetTarget()
{
    if (!InsetCapture)
    {
        return;
    }
    const int32 Width = InsetResolution;
    const int32 Height = FMath::Max(1, FMath::RoundToInt(InsetResolution / PresenterViewportAspect()));
    if (!InsetTarget || InsetTarget->SizeX != Width || InsetTarget->SizeY != Height)
    {
        InsetTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, Width, Height, RTF_RGBA8);
        InsetCapture->TextureTarget = InsetTarget;
    }
}

FVector UPresenterComponent::ComputePivot() const
{
    const AActor* Owner = GetOwner();
    const FVector PlayerLocation = Owner ? Owner->GetActorLocation() : FVector::ZeroVector;

    FVector Centroid = FVector::ZeroVector;
    int32 Count = 0;
    if (const UDemoSettingsSubsystem* Demo = GetDemo())
    {
        for (const UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            Centroid += Station->GetComponentLocation();
            ++Count;
        }
    }
    if (Count == 0)
    {
        return PlayerLocation;
    }
    return FMath::Lerp(Centroid / Count, PlayerLocation, static_cast<double>(PivotFollowPlayer));
}

void UPresenterComponent::SetObserverView(bool bOn)
{
    APlayerController* PC = GetPC();
    APawn* Pawn = Cast<APawn>(GetOwner());
    UWorld* World = GetWorld();
    if (!PC || !Pawn || !World || bOn == bObserver)
    {
        return;
    }

    if (bOn)
    {
        if (!ObserverCamera)
        {
            FActorSpawnParameters Params;
            Params.ObjectFlags |= RF_Transient;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            ObserverCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
            if (ObserverCamera && ObserverCamera->GetCameraComponent())
            {
                ObserverCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
                ObserverCamera->GetCameraComponent()->SetFieldOfView(ObserverFovDeg);
            }
        }
        if (!ObserverCamera)
        {
            return;
        }

        // Start behind and above the player, looking the way the player looks.
        OrbitYaw = PC->GetControlRotation().Yaw;
        OrbitPitch = OrbitStartPitchDeg;
        OrbitDistance = OrbitStartDistanceCm;
        bPivotValid = false;
        bObserver = true;
        UpdateObserver(0.f);

        EnsureInsetTarget();
        if (InsetCapture)
        {
            InsetCapture->bCaptureEveryFrame = true;
        }
        PC->SetViewTargetWithBlend(ObserverCamera.Get(), ViewBlendSec);
        Log(EDemoLogCategory::Session, TEXT("Observer view on: the player is still measured from their own camera"));
    }
    else
    {
        bObserver = false;
        PC->SetViewTargetWithBlend(Pawn, ViewBlendSec);
        if (InsetCapture)
        {
            InsetCapture->bCaptureEveryFrame = false;
        }
        if (GeometryLines)
        {
            GeometryLines->Flush();
        }
        Log(EDemoLogCategory::Session, TEXT("Observer view off"));
    }

    OnModeChanged.Broadcast();
}

bool UPresenterComponent::ConsumeLookInput(FVector2D LookAxis)
{
    if (!bObserver)
    {
        return false;
    }
    const APlayerController* PC = GetPC();
    if (PC && TurnPlayerKey.IsValid() && PC->IsInputKeyDown(TurnPlayerKey))
    {
        return false; // Alt held: the mouse turns the player
    }

    OrbitYaw += LookAxis.X * OrbitDegreesPerUnit;
    OrbitPitch = FMath::Clamp(OrbitPitch + (bInvertOrbitPitch ? -1.f : 1.f) * LookAxis.Y * OrbitDegreesPerUnit,
        OrbitMinPitchDeg, OrbitMaxPitchDeg);
    return true;
}

void UPresenterComponent::UpdateObserver(float DeltaTime)
{
    // 1. The player's camera is not the view target now, so the camera manager no longer turns it with the
    //    controller (it only does that for the camera it is looking through). Do it here, before the observation
    //    component samples, so the player is measured exactly as in first person.
    if (UCameraComponent* Camera = PlayerCamera.Get())
    {
        FMinimalViewInfo Unused;
        Camera->GetCameraView(DeltaTime, Unused);
        if (InsetCapture)
        {
            InsetCapture->FOVAngle = Camera->FieldOfView; // follows the tablet zoom
        }
    }

    // 2. The orbit camera.
    if (ObserverCamera)
    {
        const FVector Target = ComputePivot();
        SmoothedPivot = (bPivotValid && DeltaTime > 0.f) ? FMath::VInterpTo(SmoothedPivot, Target, DeltaTime, 4.f) : Target;
        bPivotValid = true;

        const FRotator Rotation(OrbitPitch, OrbitYaw, 0.f);
        ObserverCamera->SetActorLocationAndRotation(SmoothedPivot - Rotation.Vector() * OrbitDistance, Rotation);
    }

    // 3. The geometry behind the checks.
    DrawObserverGeometry();
}

void UPresenterComponent::DrawObserverGeometry()
{
    if (!GeometryLines)
    {
        return;
    }
    GeometryLines->Flush();

    UWorld* World = GetWorld();
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const UCameraComponent* Camera = PlayerCamera.Get();
    if (!World || !Demo || !Camera || !Demo->GetShowVisuals())
    {
        return;
    }

    const FDetectionSettings S = Demo->GetSettings();
    const FVector Eye = Camera->GetComponentLocation();
    const FQuat Q = Camera->GetComponentQuat();
    const FVector Forward = Q.GetForwardVector();
    const FVector Right = Q.GetRightVector();
    const FVector Up = Q.GetUpVector();
    const float T = LineThicknessCm;
    const uint8 Front = SDPG_Foreground; // drawn over walls, so a blocked ray still shows where it was stopped

    auto Line = [this, T, Front](const FVector& A, const FVector& B, const FLinearColor& Colour)
    {
        GeometryLines->DrawLine(A, B, Colour, Front, T);
    };
    // Deviation from the guide: lambda Cross renamed MarkCross; in the unity build it hid DetectionEvaluator.cpp's
    // file-local Cross (C4459, an error).
    auto MarkCross = [&Line](const FVector& At, double Size, const FLinearColor& Colour)
    {
        Line(At - FVector(Size, 0.0, 0.0), At + FVector(Size, 0.0, 0.0), Colour);
        Line(At - FVector(0.0, Size, 0.0), At + FVector(0.0, Size, 0.0), Colour);
        Line(At - FVector(0.0, 0.0, Size), At + FVector(0.0, 0.0, Size), Colour);
    };

    // The eye.
    MarkCross(Eye, 8.0, FLinearColor::White);

    // The view frustum: what "on screen" means.
    if (bDrawFrustum)
    {
        const double TanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Camera->FieldOfView) * 0.5));
        const double TanV = TanH / PresenterViewportAspect();
        const double L = FrustumLengthCm;
        const FVector Corners[4] = {
            Eye + (Forward + Right * TanH + Up * TanV) * L,
            Eye + (Forward - Right * TanH + Up * TanV) * L,
            Eye + (Forward - Right * TanH - Up * TanV) * L,
            Eye + (Forward + Right * TanH - Up * TanV) * L,
        };
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Line(Eye, Corners[Index], GFrustum);
            Line(Corners[Index], Corners[(Index + 1) % 4], GFrustum);
        }
    }

    const TArray<UHazardEvidenceComponent*> Stations = Demo->GetStations();

    // The centre cone, drawn out to the nearest station so you can see whether its centre falls inside.
    if (bDrawCentreCone && S.CentreConeDeg < 89.f)
    {
        double Length = 600.0;
        double Nearest = TNumericLimits<double>::Max();
        for (const UHazardEvidenceComponent* Station : Stations)
        {
            Nearest = FMath::Min(Nearest, FVector::Dist(Eye, Station->GetComponentLocation()));
        }
        if (Nearest < TNumericLimits<double>::Max())
        {
            Length = FMath::Clamp(Nearest, 100.0, static_cast<double>(S.MaxDistanceCm));
        }

        const double Radius = Length * FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.CentreConeDeg)));
        const FVector Base = Eye + Forward * Length;
        const int32 Segments = 32;
        FVector Previous = Base + Right * Radius;
        for (int32 Index = 1; Index <= Segments; ++Index)
        {
            const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
            const FVector Next = Base + (Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Radius;
            Line(Previous, Next, GCone);
            Previous = Next;
        }
        Line(Eye, Base + Right * Radius, GCone);
        Line(Eye, Base - Right * Radius, GCone);
        Line(Eye, Base + Up * Radius, GCone);
        Line(Eye, Base - Up * Radius, GCone);
        Line(Eye, Base, GCone);
    }

    // Sight rays to every sample point: green when clear; grey to the blocker, then red, when blocked.
    // The verdict comes from the same TraceStation the checks use.
    if (bDrawSightRays)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(PresenterRays), /*bTraceComplex=*/ true);
        Params.AddIgnoredActor(GetOwner());

        for (const UHazardEvidenceComponent* Station : Stations)
        {
            const FSightTestResult Sight = UHazardSightLibrary::TraceStation(this, Station, Eye, GetOwner(), /*bDrawDebug=*/ false);
            for (int32 Index = 0; Index < Sight.Points.Num() && Index < Sight.PointClear.Num(); ++Index)
            {
                const FVector& Point = Sight.Points[Index];
                if (Sight.PointClear[Index])
                {
                    Line(Eye, Point, GRayClear);
                    continue;
                }

                FHitResult Hit;
                const bool bHit = World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_HazardSight, Params);
                const FVector Stop = bHit ? FVector(Hit.ImpactPoint) : Point;
                Line(Eye, Stop, GRayToBlocker);
                Line(Stop, Point, GRayBlocked);
                MarkCross(Stop, 4.0, GRayBlocked);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Console commands: hd.Student, hd.Observer, hd.ResetSession, hd.Shuffle, hd.Rescore
// ---------------------------------------------------------------------------

namespace
{
    UPresenterComponent* PresenterIn(UWorld* World)
    {
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        return Pawn ? Pawn->FindComponentByClass<UPresenterComponent>() : nullptr;
    }

    void PresenterReport(const FString& Message, float Seconds = 8.f)
    {
        UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
        if (GEngine)
        {
            GEngine->AddOnScreenDebugMessage(-1, Seconds, FColor::Cyan, Message);
        }
    }

    bool OnOffArg(const TArray<FString>& Args, bool bCurrent)
    {
        return Args.Num() > 0 ? (FCString::Atoi(*Args[0]) != 0) : !bCurrent;
    }

    FAutoConsoleCommandWithWorldAndArgs GHazardStudentCommand(
        TEXT("hd.Student"),
        TEXT("Student view: hd.Student 1 hides all measurement, hd.Student 0 shows it, hd.Student on its own toggles"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UPresenterComponent* Presenter = PresenterIn(World))
            {
                Presenter->SetStudentView(OnOffArg(Args, Presenter->IsStudentView()));
            }
            else
            {
                PresenterReport(TEXT("hd.Student: no Presenter component on the player pawn."));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardObserverCommand(
        TEXT("hd.Observer"),
        TEXT("Observer view: hd.Observer 1 or 0, or hd.Observer on its own to toggle"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UPresenterComponent* Presenter = PresenterIn(World))
            {
                Presenter->SetObserverView(OnOffArg(Args, Presenter->IsObserverView()));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardResetSessionCommand(
        TEXT("hd.ResetSession"),
        TEXT("Save the log, then clear flags, results, samples and the log, and return the player to the start"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UPresenterComponent* Presenter = PresenterIn(World))
            {
                Presenter->ResetSessionWithNote(TEXT("hd.ResetSession"));
                PresenterReport(FString::Printf(TEXT("Session %d started"), Presenter->GetSessionNumber()));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardShuffleCommand(
        TEXT("hd.Shuffle"),
        TEXT("Shuffle stations, then reset: hd.Shuffle [seed] [both|variants|positions]. Without a seed a new one is drawn and logged."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            UPresenterComponent* Presenter = PresenterIn(World);
            if (!Presenter)
            {
                return;
            }
            const int32 Seed = (Args.Num() > 0 && Args[0].IsNumeric()) ? FCString::Atoi(*Args[0]) : -1;
            const FString Mode = Args.Num() > 1 ? Args[1].ToLower() : FString(TEXT("both"));
            const bool bVariants = Mode != TEXT("positions");
            const bool bPositions = Mode != TEXT("variants");
            const int32 Used = Presenter->Shuffle(bVariants, bPositions, Seed);
            PresenterReport(FString::Printf(TEXT("Shuffled (%s) with seed %d"), *Mode, Used));
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardRescoreCommand(
        TEXT("hd.Rescore"),
        TEXT("Re-judge this session under the current settings; prints the comparison and shows the rescore panel"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UPresenterComponent* Presenter = PresenterIn(World))
            {
                Presenter->Rescore();
                if (const FRescoreComparison* Rescore = Presenter->GetRescore())
                {
                    PresenterReport(Rescore->ToText(), 20.f);
                }
            }
        }));
}
