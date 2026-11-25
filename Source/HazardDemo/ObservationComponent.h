// ObservationComponent.h
// Lives on the player pawn. Samples the six observation checks for every hazard station
// at the configured rate, keeps the raw history, and builds the step 2 text readout.
// Step 3: per-point visibility results, a turn-rate history and per-station getters.
// Step 4: episodes, attended time and the observed state per station (via FEpisodeTracker),
// logging of check flips and episode events, and hd.Verify (live state against a replay of the raw history).
// Step 5: named pause reasons, so the tablet's menus and the manual pause key never undo each other.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HazardDemoTypes.h"
#include "ObservationTimeline.h"
#include "ObservationComponent.generated.h"

class UCameraComponent;
class UHazardEvidenceComponent;
class UDemoSettingsSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnObservationSampled);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UObservationComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UObservationComponent();

    /** Camera to measure from. Left empty, the first camera component on the owner is used. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observation")
    TObjectPtr<UCameraComponent> Camera;

    /** Set by the inspection tablet from step 5; recorded in every sample. */
    UPROPERTY(BlueprintReadWrite, Category = "Observation")
    bool bTabletUp = false;

    /** Seconds of turn-rate history kept for the steadiness gauge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observation", meta = (ClampMin = "1"))
    float TurnRateHistorySeconds = 30.f;

    /** Log each check flipping between pass and fail (category CHECK). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observation")
    bool bLogCheckFlips = true;

    // ---- Control ----

    /** Manual pause (the P key). Same as SetPauseReason("Manual", bInPaused). */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void SetPaused(bool bInPaused);

    /**
     * Pauses or resumes sampling for one named reason, e.g. "Classify" or "Report" (step 5).
     * Sampling runs only while no reason is active, so one menu closing never resumes sampling another still needs paused.
     * Pausing ends open episodes, so menu time never counts as looking.
     */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void SetPauseReason(FName Reason, bool bActive);

    UFUNCTION(BlueprintPure, Category = "Observation")
    bool IsPaused() const { return bPaused; }

    /** Clears samples, episodes and states, e.g. on session reset. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void ClearHistory();

    // ---- Samples ----

    /** The most recent sample of each station, in station order. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    TArray<FObsSample> GetLatestSamples() const;

    /** The most recent sample of one station. False if it has not been sampled yet. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    bool GetLatestSample(FName StationId, FObsSample& OutSample) const;

    /** The most recent per-point visibility result of one station. False if none yet. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    bool GetLatestSight(FName StationId, FSightTestResult& OutSight) const;

    /** Increases by one every sampling round; lets visuals update only when there is something new. */
    UFUNCTION(BlueprintPure, Category = "Observation")
    int32 GetSampleRound() const { return SampleRounds; }

    /** (time, peak turn rate) per sampling round, oldest first, covering TurnRateHistorySeconds. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    TArray<FVector2D> GetTurnRateHistory() const { return TurnRateHistory; }

    /** Number of samples kept this session (all stations). */
    UFUNCTION(BlueprintPure, Category = "Observation")
    int32 GetHistoryCount() const { return History.Num(); }

    // ---- Episodes and observed state (step 4) ----

    /** Episodes, attended time and observed state of one station. False if it has not been sampled yet. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    bool GetStationState(FName StationId, FStationObsState& OutState) const;

    /** Every episode of one station so far, oldest first, including glances and the open one. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    TArray<FEpisode> GetEpisodes(FName StationId) const;

    /**
     * Rebuilds every station's timeline from the stored raw samples and compares it with the live one:
     * once with the stored verdicts, once recomputing the checks under the current settings.
     */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    FString VerifyAgainstReplay() const;

    // ---- Text readout (step 2) ----

    /** Multi-line text for the step 2 panel: each check's value, limit and PASS/FAIL per station. */
    UFUNCTION(BlueprintPure, Category = "Observation")
    FText BuildReadout() const;

    // ---- C++ access without copies ----

    const TArray<FObsSample>& GetHistory() const { return History; }
    const TArray<FVector2D>& GetTurnRateHistoryRef() const { return TurnRateHistory; }
    const FEpisodeTracker* FindTracker(FName StationId) const { return Trackers.Find(StationId); }

    /** Fires after every sampling round; panels can refresh on it. */
    UPROPERTY(BlueprintAssignable, Category = "Observation")
    FOnObservationSampled OnSampled;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    /** Takes one sample of every station, updates the trackers and logs what changed. */
    void TakeSamples();

    /** Measures one station from the cached view. Also returns the per-point visibility result. */
    FObsSample MeasureStation(const UHazardEvidenceComponent* Station, const FDetectionSettings& Settings,
        float RangeLimitCm, float Now, FSightTestResult& OutSight) const;

    /** Projects a world point through the cached camera view to 0..1 viewport coordinates. False if behind the camera. */
    bool ProjectToViewport(const FVector& WorldPoint, FVector2D& OutUV) const;

    /** Logs each of the six checks whose result differs between two samples of one station. */
    void LogCheckFlips(const FObsSample& Before, const FObsSample& After, const FDetectionSettings& Settings,
        UDemoSettingsSubsystem* Demo) const;

    /** Logs tracker events for one station. */
    void LogTimelineEvents(const TArray<FTimelineEvent>& Events, const FObsSample* Sample, FName StationId,
        const FDetectionSettings& Settings, UDemoSettingsSubsystem* Demo) const;

    UDemoSettingsSubsystem* GetDemo() const;

    /** Switches sampling off or on; Reason names what caused the switch, for the log. */
    void ApplyPause(bool bNowPaused, FName Reason);

    TSet<FName> PauseReasons;
    bool bPaused = false;
    bool bNextIsFirstAfterPause = false;
    float TimeSinceSample = 0.f;
    float PeakTurnRateSinceSample = 0.f;
    float LastRoundTime = -1.f;
    FQuat PreviousCameraQuat = FQuat::Identity;
    bool bHasPreviousQuat = false;
    int32 SampleRounds = 0;

    // The camera's own view, cached at each sampling round.
    FVector ViewLocation = FVector::ZeroVector;
    FQuat ViewRotation = FQuat::Identity;
    double TanHalfHorizontalFov = 1.0;
    double ViewAspectRatio = 16.0 / 9.0;

    TMap<FName, FObsSample> Latest;
    TMap<FName, FSightTestResult> LatestSight;
    TMap<FName, FEpisodeTracker> Trackers;
    TArray<FObsSample> History;
    TArray<FVector2D> TurnRateHistory;
};
