// ObservationComponent.cpp

#include "ObservationComponent.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
    // Not called Deg: unity builds merge this file with the overlay, whose local Deg would then hide it (C4459).
    const TCHAR* const DegreeSign = TEXT("°");

    const TCHAR* const CheckNames[6] =
    {
        TEXT("In range"), TEXT("On screen"), TEXT("Near centre"), TEXT("Big enough"), TEXT("Not blocked"), TEXT("Steady")
    };

    bool CheckPassed(const FObsSample& S, int32 Index)
    {
        switch (Index)
        {
        case 0:  return S.bInRange;
        case 1:  return S.bOnScreen;
        case 2:  return S.bCentred;
        case 3:  return S.bBigEnough;
        case 4:  return S.bVisible;
        default: return S.bSteady;
        }
    }

    /** The numbers behind a check's result, e.g. "v 0.40 < 0.50". */
    FString CheckDetail(const FObsSample& S, int32 Index, const FDetectionSettings& Set)
    {
        const bool bPass = CheckPassed(S, Index);
        switch (Index)
        {
        case 0:
            return FString::Printf(TEXT("%.1f m %s %.1f m"), S.DistanceCm / 100.f, bPass ? TEXT("<=") : TEXT(">"), S.RangeLimitCm / 100.f);
        case 1:
            return bPass ? FString(TEXT("on screen")) : FString(TEXT("off screen"));
        case 2:
            return FString::Printf(TEXT("theta %.1f%s %s %.1f%s"), S.ThetaDeg, DegreeSign, bPass ? TEXT("<=") : TEXT(">"), Set.CentreConeDeg, DegreeSign);
        case 3:
            return FString::Printf(TEXT("alpha %.1f%s %s %.1f%s"), S.AlphaDeg, DegreeSign, bPass ? TEXT(">=") : TEXT("<"), Set.MinSizeDeg, DegreeSign);
        case 4:
            return FString::Printf(TEXT("v %.2f %s %.2f"), S.VisibleShare, bPass ? TEXT(">=") : TEXT("<"), Set.MinVisibleShare);
        default:
            return FString::Printf(TEXT("%.0f%s/s %s %.0f%s/s"), S.TurnRateDegPerSec, DegreeSign, bPass ? TEXT("<=") : TEXT(">"), Set.MaxTurnRateDegPerSec, DegreeSign);
        }
    }
}

UObservationComponent::UObservationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;

    // Run after movement and camera updates, so each sample sees this frame's view.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UObservationComponent::BeginPlay()
{
    Super::BeginPlay();

    if (!Camera && GetOwner())
    {
        Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
    }

    if (!Camera)
    {
        UE_LOG(LogTemp, Warning, TEXT("ObservationComponent on %s found no camera; nothing will be sampled."),
            *GetNameSafe(GetOwner()));
    }
}

UDemoSettingsSubsystem* UObservationComponent::GetDemo() const
{
    UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

void UObservationComponent::SetPaused(bool bInPaused)
{
    SetPauseReason(TEXT("Manual"), bInPaused);
}

void UObservationComponent::SetPauseReason(FName Reason, bool bActive)
{
    const bool bWasPaused = PauseReasons.Num() > 0;
    if (bActive)
    {
        PauseReasons.Add(Reason);
    }
    else
    {
        PauseReasons.Remove(Reason);
    }

    const bool bNowPaused = PauseReasons.Num() > 0;
    if (bNowPaused != bWasPaused)
    {
        ApplyPause(bNowPaused, Reason);
    }
}

void UObservationComponent::ApplyPause(bool bNowPaused, FName Reason)
{
    bPaused = bNowPaused;
    TimeSinceSample = 0.f;
    PeakTurnRateSinceSample = 0.f;
    LastRoundTime = -1.f; // the first sample after a pause stands for one nominal interval

    UDemoSettingsSubsystem* Demo = GetDemo();

    if (bPaused)
    {
        // End open episodes now, so the display and the log show them closed at once.
        const FDetectionSettings Settings = Demo ? Demo->GetSettings() : FDetectionSettings();
        for (TPair<FName, FEpisodeTracker>& Pair : Trackers)
        {
            TArray<FTimelineEvent> Events;
            Pair.Value.Break(&Events);
            LogTimelineEvents(Events, Latest.Find(Pair.Key), Pair.Key, Settings, Demo);
        }
    }
    else
    {
        // Replay closes episodes at this marker too, so live and replay agree.
        bNextIsFirstAfterPause = true;
    }

    if (Demo)
    {
        Demo->AddLog(EDemoLogCategory::Session, FString::Printf(TEXT("Observation %s (%s)"),
            bPaused ? TEXT("paused") : TEXT("resumed"), *Reason.ToString()));
    }
}

void UObservationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!Camera || DeltaTime <= 0.f)
    {
        return;
    }

    // Turn rate is measured every frame and the peak kept until the next sample.
    // Reading rotation only at sample time would miss a quick flick and back.
    const FQuat CurrentQuat = Camera->GetComponentQuat();
    if (bHasPreviousQuat)
    {
        const float DegreesThisFrame = FMath::RadiansToDegrees(static_cast<float>(CurrentQuat.AngularDistance(PreviousCameraQuat)));
        PeakTurnRateSinceSample = FMath::Max(PeakTurnRateSinceSample, DegreesThisFrame / DeltaTime);
    }
    PreviousCameraQuat = CurrentQuat;
    bHasPreviousQuat = true;

    if (bPaused)
    {
        PeakTurnRateSinceSample = 0.f;
        return;
    }

    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }

    const float Interval = 1.f / FMath::Max(Demo->GetSettings().SampleRateHz, 1.f);

    TimeSinceSample += DeltaTime;
    if (TimeSinceSample >= Interval)
    {
        // Drop any backlog after a hitch rather than firing a burst of catch-up samples.
        TimeSinceSample = FMath::Fmod(TimeSinceSample, Interval);
        TakeSamples();
        PeakTurnRateSinceSample = 0.f;
    }
}

void UObservationComponent::TakeSamples()
{
    UWorld* World = GetWorld();
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (!World || !Demo || !Camera)
    {
        return;
    }

    // Cache this camera's own view. Never use the player controller's current view target:
    // in observer view (step 7) that is a different camera.
    ViewLocation = Camera->GetComponentLocation();
    ViewRotation = Camera->GetComponentQuat();
    TanHalfHorizontalFov = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Camera->FieldOfView) * 0.5));

    ViewAspectRatio = 16.0 / 9.0;
    if (GEngine && GEngine->GameViewport)
    {
        FVector2D ViewportSize;
        GEngine->GameViewport->GetViewportSize(ViewportSize);
        if (ViewportSize.Y > 0.0)
        {
            ViewAspectRatio = ViewportSize.X / ViewportSize.Y;
        }
    }

    const FDetectionSettings Settings = Demo->GetSettings();
    const float Now = World->GetTimeSeconds();

    // The time this round stands for: since the previous round, capped at twice the nominal interval.
    const float Nominal = 1.f / FMath::Max(Settings.SampleRateHz, 1.f);
    const float RoundInterval = LastRoundTime < 0.f ? Nominal : FMath::Clamp(Now - LastRoundTime, 0.f, 2.f * Nominal);
    LastRoundTime = Now;

    const bool bFirstAfterPause = bNextIsFirstAfterPause;
    bNextIsFirstAfterPause = false;

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const FName Id = Station->StationId;

        FSightTestResult Sight;
        FObsSample Sample = MeasureStation(Station, Settings, Demo->GetRangeLimitFor(Station), Now, Sight);
        Sample.IntervalSec = RoundInterval;
        Sample.RangeOverrideCm = Station->MaxDistanceOverride > 0.f ? Station->MaxDistanceOverride : 0.f;
        Sample.bFirstAfterPause = bFirstAfterPause;

        // Log the checks that flipped since this station's previous sample.
        if (const FObsSample* Previous = Latest.Find(Id))
        {
            LogCheckFlips(*Previous, Sample, Settings, Demo);
        }

        // Episodes, attended time and the observed state.
        FEpisodeTracker* Tracker = Trackers.Find(Id);
        if (!Tracker)
        {
            Tracker = &Trackers.Add(Id, FEpisodeTracker(Id));
        }
        TArray<FTimelineEvent> Events;
        Tracker->AddSample(Sample, Sample.bAttended, Settings, &Events);
        LogTimelineEvents(Events, &Sample, Id, Settings, Demo);

        Latest.Add(Id, Sample);
        LatestSight.Add(Id, MoveTemp(Sight));
        History.Add(Sample);
    }

    // One turn-rate entry per round, trimmed to the history window.
    TurnRateHistory.Add(FVector2D(Now, PeakTurnRateSinceSample));
    const double Oldest = Now - TurnRateHistorySeconds;
    int32 FirstKept = 0;
    while (FirstKept < TurnRateHistory.Num() && TurnRateHistory[FirstKept].X < Oldest)
    {
        ++FirstKept;
    }
    if (FirstKept > 0)
    {
        TurnRateHistory.RemoveAt(0, FirstKept);
    }

    ++SampleRounds;
    OnSampled.Broadcast();
}

FObsSample UObservationComponent::MeasureStation(const UHazardEvidenceComponent* Station, const FDetectionSettings& Settings,
    float RangeLimitCm, float Now, FSightTestResult& OutSight) const
{
    FObsSample Out;
    Out.Time = Now;
    Out.StationId = Station->StationId;
    Out.bTabletUp = bTabletUp;
    Out.RangeLimitCm = RangeLimitCm;
    Out.TurnRateDegPerSec = PeakTurnRateSinceSample;

    const FVector Centre = Station->GetComponentLocation();
    const FVector ToCentre = Centre - ViewLocation;
    const double CentreDistance = ToCentre.Size();

    // 1. In range: distance to the closest point on the box, so large boxes behave sensibly.
    Out.DistanceCm = static_cast<float>(FVector::Dist(ViewLocation, Station->GetClosestPointOnBox(ViewLocation)));
    Out.bInRange = Out.DistanceCm <= RangeLimitCm;

    // 2. On screen: the centre or any corner projects inside the viewport.
    TArray<FVector> Corners;
    Station->GetCorners(Corners);
    Corners.Add(Centre);

    bool bAnyInFront = false;
    bool bAnyInside = false;
    FVector2D RectMin(TNumericLimits<double>::Max());
    FVector2D RectMax(-TNumericLimits<double>::Max());

    for (const FVector& Point : Corners)
    {
        FVector2D UV;
        if (ProjectToViewport(Point, UV))
        {
            bAnyInFront = true;
            RectMin = RectMin.ComponentMin(UV);
            RectMax = RectMax.ComponentMax(UV);
            bAnyInside |= (UV.X >= 0.0 && UV.X <= 1.0 && UV.Y >= 0.0 && UV.Y <= 1.0);
        }
    }

    Out.bOnScreen = bAnyInside;
    if (bAnyInFront)
    {
        Out.ScreenRectMin = RectMin;
        Out.ScreenRectMax = RectMax;
    }

    FVector2D CentreUV;
    Out.ScreenCentre = ProjectToViewport(Centre, CentreUV) ? CentreUV : FVector2D(-1.0, -1.0);

    // 3. Near centre: angle between the camera's forward direction and the box centre.
    const double CosTheta = CentreDistance > UE_KINDA_SMALL_NUMBER
        ? FVector::DotProduct(ViewRotation.GetForwardVector(), ToCentre / CentreDistance)
        : 1.0;
    Out.ThetaDeg = static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CosTheta, -1.0, 1.0))));
    Out.bCentred = Out.ThetaDeg <= Settings.CentreConeDeg;

    // 4. Big enough: apparent size 2 * atan(r / d), with r = half the box diagonal.
    const double Radius = Station->GetBoundingRadius();
    Out.AlphaDeg = CentreDistance > Radius
        ? static_cast<float>(FMath::RadiansToDegrees(2.0 * FMath::Atan(Radius / CentreDistance)))
        : 180.f;
    Out.bBigEnough = Out.AlphaDeg >= Settings.MinSizeDeg;

    // 5. Not blocked: share of sample points with a clear line of sight (step 1 rule).
    OutSight = UHazardSightLibrary::TraceStation(this, Station, ViewLocation, GetOwner(), /*bDrawDebug=*/ false);
    Out.VisibleShare = OutSight.VisibleShare;
    Out.bVisible = Out.VisibleShare >= Settings.MinVisibleShare;

    // 6. Steady: peak turn rate since the previous sample.
    Out.bSteady = Out.TurnRateDegPerSec <= Settings.MaxTurnRateDegPerSec;

    Out.bAttended = Out.bInRange && Out.bOnScreen && Out.bCentred && Out.bBigEnough && Out.bVisible && Out.bSteady;
    return Out;
}

bool UObservationComponent::ProjectToViewport(const FVector& WorldPoint, FVector2D& OutUV) const
{
    return UHazardSightLibrary::ProjectToViewport01(ViewLocation, ViewRotation, TanHalfHorizontalFov, ViewAspectRatio, WorldPoint, OutUV);
}

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------

void UObservationComponent::LogCheckFlips(const FObsSample& Before, const FObsSample& After, const FDetectionSettings& Settings,
    UDemoSettingsSubsystem* Demo) const
{
    if (!Demo || !bLogCheckFlips)
    {
        return;
    }

    for (int32 Index = 0; Index < 6; ++Index)
    {
        const bool bNow = CheckPassed(After, Index);
        if (bNow != CheckPassed(Before, Index))
        {
            Demo->AddLog(EDemoLogCategory::Check, FString::Printf(TEXT("Station %s  %s -> %s  (%s)"),
                *After.StationId.ToString(), CheckNames[Index], bNow ? TEXT("PASS") : TEXT("FAIL"), *CheckDetail(After, Index, Settings)));
        }
    }
}

void UObservationComponent::LogTimelineEvents(const TArray<FTimelineEvent>& Events, const FObsSample* Sample, FName StationId,
    const FDetectionSettings& Settings, UDemoSettingsSubsystem* Demo) const
{
    if (!Demo)
    {
        return;
    }

    const FString Id = StationId.ToString();
    for (const FTimelineEvent& Event : Events)
    {
        FString Message;
        switch (Event.Kind)
        {
        case FTimelineEvent::EKind::EpisodeStarted:
            Message = Sample
                ? FString::Printf(TEXT("Station %s  episode started  (theta %.1f%s, alpha %.1f%s, v %.2f)"),
                    *Id, Sample->ThetaDeg, DegreeSign, Sample->AlphaDeg, DegreeSign, Sample->VisibleShare)
                : FString::Printf(TEXT("Station %s  episode started"), *Id);
            break;
        case FTimelineEvent::EKind::EpisodeCounted:
            Message = FString::Printf(TEXT("Station %s  episode reached %.1f s and counts  (attended %.1f s)"),
                *Id, Event.DurationSec, Event.AttendedSec);
            break;
        case FTimelineEvent::EKind::EpisodeEnded:
            Message = FString::Printf(TEXT("Station %s  episode ended after %.1f s  (attended %.1f s over %d episodes)"),
                *Id, Event.DurationSec, Event.AttendedSec, Event.EpisodeCount);
            break;
        case FTimelineEvent::EKind::GlanceEnded:
            Message = FString::Printf(TEXT("Station %s  glance of %.1f s, under %.1f s, not counted"),
                *Id, Event.DurationSec, Settings.EpisodeMinSec);
            break;
        case FTimelineEvent::EKind::Observed:
            Message = FString::Printf(TEXT("Station %s  OBSERVED  (%.1f s attended over %d episodes)"),
                *Id, Event.AttendedSec, Event.EpisodeCount);
            break;
        }
        Demo->AddLog(EDemoLogCategory::Obs, Message);
    }
}

// ---------------------------------------------------------------------------
// Getters
// ---------------------------------------------------------------------------

TArray<FObsSample> UObservationComponent::GetLatestSamples() const
{
    TArray<FObsSample> Out;
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return Out;
    }

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        if (const FObsSample* Sample = Latest.Find(Station->StationId))
        {
            Out.Add(*Sample);
        }
    }
    return Out;
}

bool UObservationComponent::GetLatestSample(FName StationId, FObsSample& OutSample) const
{
    if (const FObsSample* Sample = Latest.Find(StationId))
    {
        OutSample = *Sample;
        return true;
    }
    return false;
}

bool UObservationComponent::GetLatestSight(FName StationId, FSightTestResult& OutSight) const
{
    if (const FSightTestResult* Sight = LatestSight.Find(StationId))
    {
        OutSight = *Sight;
        return true;
    }
    return false;
}

bool UObservationComponent::GetStationState(FName StationId, FStationObsState& OutState) const
{
    if (const FEpisodeTracker* Tracker = Trackers.Find(StationId))
    {
        OutState = Tracker->GetState();
        return true;
    }
    return false;
}

TArray<FEpisode> UObservationComponent::GetEpisodes(FName StationId) const
{
    const FEpisodeTracker* Tracker = Trackers.Find(StationId);
    return Tracker ? Tracker->GetEpisodes() : TArray<FEpisode>();
}

void UObservationComponent::ClearHistory()
{
    History.Reset();
    Latest.Reset();
    LatestSight.Reset();
    Trackers.Reset();
    TurnRateHistory.Reset();
    SampleRounds = 0;
    LastRoundTime = -1.f;

    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->AddLog(EDemoLogCategory::Session, TEXT("Observation history cleared"));
    }
}

// ---------------------------------------------------------------------------
// Text readout (step 2)
// ---------------------------------------------------------------------------

FText UObservationComponent::BuildReadout() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return FText::FromString(TEXT("No demo subsystem in this world."));
    }

    const FDetectionSettings S = Demo->GetSettings();
    auto PassFail = [](bool bPass) { return bPass ? TEXT("PASS") : TEXT("FAIL"); };

    FString Out = FString::Printf(TEXT("OBSERVATION   %.0f Hz   round %d   samples %d%s\n"),
        S.SampleRateHz, SampleRounds, History.Num(), bPaused ? TEXT("   PAUSED") : TEXT(""));

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const FObsSample* Sample = Latest.Find(Station->StationId);

        Out += FString::Printf(TEXT("\nStation %s (%s)%s\n"),
            *Station->StationId.ToString(),
            *UEnum::GetDisplayValueAsText(Station->Variant).ToString(),
            (Sample && Sample->bAttended) ? TEXT("   ATTENDED") : TEXT(""));

        if (!Sample)
        {
            Out += TEXT("  no sample yet\n");
            continue;
        }

        Out += FString::Printf(TEXT("  In range    %7.1f m    <= %6.1f m      %s\n"),
            Sample->DistanceCm / 100.f, Sample->RangeLimitCm / 100.f, PassFail(Sample->bInRange));
        Out += FString::Printf(TEXT("  On screen   %-9s                    %s\n"),
            Sample->bOnScreen ? TEXT("yes") : TEXT("no"), PassFail(Sample->bOnScreen));
        Out += FString::Printf(TEXT("  Centred     %7.1f deg  <= %6.1f deg    %s\n"),
            Sample->ThetaDeg, S.CentreConeDeg, PassFail(Sample->bCentred));
        Out += FString::Printf(TEXT("  Big enough  %7.1f deg  >= %6.1f deg    %s\n"),
            Sample->AlphaDeg, S.MinSizeDeg, PassFail(Sample->bBigEnough));
        Out += FString::Printf(TEXT("  Visible     %7.2f      >= %6.2f        %s\n"),
            Sample->VisibleShare, S.MinVisibleShare, PassFail(Sample->bVisible));
        Out += FString::Printf(TEXT("  Steady      %7.0f d/s  <= %6.0f d/s    %s\n"),
            Sample->TurnRateDegPerSec, S.MaxTurnRateDegPerSec, PassFail(Sample->bSteady));

        if (const FEpisodeTracker* Tracker = Trackers.Find(Station->StationId))
        {
            const FStationObsState& State = Tracker->GetState();
            Out += FString::Printf(TEXT("  Attended    %7.2f s    >= %6.2f s      %s\n"),
                State.AttendedSec, S.AttendedMinSec, State.bObserved ? TEXT("OBSERVED") : TEXT(""));
        }
    }

    return FText::FromString(Out);
}

// ---------------------------------------------------------------------------
// Replay check
// ---------------------------------------------------------------------------

FString UObservationComponent::VerifyAgainstReplay() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return TEXT("No demo subsystem in this world.");
    }

    const FDetectionSettings Settings = Demo->GetSettings();
    const TMap<FName, FEpisodeTracker> Stored = HazardTimeline::Replay(History, Settings, /*bRecomputeChecks=*/ false);
    const TMap<FName, FEpisodeTracker> Recomputed = HazardTimeline::Replay(History, Settings, /*bRecomputeChecks=*/ true);

    auto Describe = [](const FStationObsState& S)
    {
        return FString::Printf(TEXT("attended %.2f s, %d episodes, %d glances, observed %s"),
            S.AttendedSec, S.EpisodeCount, S.GlanceCount,
            S.bObserved ? *UDemoSettingsSubsystem::FormatClock(S.ObservedTime) : TEXT("no"));
    };

    auto Matches = [](const FStationObsState& A, const FStationObsState& B)
    {
        return FMath::IsNearlyEqual(A.AttendedSec, B.AttendedSec, 1e-3f)
            && A.EpisodeCount == B.EpisodeCount
            && A.GlanceCount == B.GlanceCount
            && A.bObserved == B.bObserved
            && FMath::IsNearlyEqual(A.ObservedTime, B.ObservedTime, 1e-3f);
    };

    FString Out = FString::Printf(TEXT("Replay of %d stored samples\n"), History.Num());

    TArray<FName> Ids;
    Trackers.GetKeys(Ids);
    Ids.Sort(FNameLexicalLess());

    for (const FName& Id : Ids)
    {
        const FStationObsState& Live = Trackers[Id].GetState();
        Out += FString::Printf(TEXT("Station %s live:        %s\n"), *Id.ToString(), *Describe(Live));

        if (const FEpisodeTracker* FromStored = Stored.Find(Id))
        {
            Out += FString::Printf(TEXT("  stored verdicts:     %s  %s\n"), *Describe(FromStored->GetState()),
                Matches(Live, FromStored->GetState()) ? TEXT("MATCH") : TEXT("DIFFERS"));
        }
        if (const FEpisodeTracker* FromRecomputed = Recomputed.Find(Id))
        {
            Out += FString::Printf(TEXT("  recomputed checks:   %s  %s\n"), *Describe(FromRecomputed->GetState()),
                Matches(Live, FromRecomputed->GetState()) ? TEXT("MATCH") : TEXT("DIFFERS"));
        }
    }

    Out += TEXT("Differences are expected only if settings changed during the session.");
    return Out;
}

namespace
{
    FAutoConsoleCommandWithWorldAndArgs GHazardVerifyCommand(
        TEXT("hd.Verify"),
        TEXT("Rebuild every station's timeline from the stored raw samples and compare it with the live one"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
            APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
            const UObservationComponent* Observation = Pawn ? Pawn->FindComponentByClass<UObservationComponent>() : nullptr;

            const FString Report = Observation
                ? Observation->VerifyAgainstReplay()
                : FString(TEXT("hd.Verify: no Observation component on the player pawn."));

            UE_LOG(LogTemp, Display, TEXT("%s"), *Report);
            if (GEngine)
            {
                GEngine->AddOnScreenDebugMessage(-1, 12.f, FColor::Cyan, Report);
            }
        }));
}
