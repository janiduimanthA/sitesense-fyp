// ObservationComponent.h
// Lives on the player pawn. Samples the six observation checks for every hazard station
// at the configured rate, keeps the raw history, and builds the step 2 text readout.
// Step 3 adds per-point visibility results, a turn-rate history and per-station getters
// for the level visuals and the on-screen overlay.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HazardDemoTypes.h"
#include "ObservationComponent.generated.h"

class UCameraComponent;
class UHazardEvidenceComponent;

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

    /** Stops sampling, for example while a menu has focus, so menu time never counts as looking. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void SetPaused(bool bInPaused);

    UFUNCTION(BlueprintPure, Category = "Observation")
    bool IsPaused() const { return bPaused; }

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

    /** Clears the history and latest samples, e.g. on session reset. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void ClearHistory();

    /** Multi-line text for the step 2 panel: each check's value, limit and PASS/FAIL per station. */
    UFUNCTION(BlueprintPure, Category = "Observation")
    FText BuildReadout() const;

    /** Every sample taken this session, oldest first. C++ only; the evaluator reads it in step 6. */
    const TArray<FObsSample>& GetHistory() const { return History; }

    /** The turn-rate history without a copy, for the overlay. */
    const TArray<FVector2D>& GetTurnRateHistoryRef() const { return TurnRateHistory; }

    /** Fires after every sampling round; panels can refresh on it. */
    UPROPERTY(BlueprintAssignable, Category = "Observation")
    FOnObservationSampled OnSampled;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    /** Takes one sample of every station. */
    void TakeSamples();

    /** Measures one station from the cached view. Also returns the per-point visibility result. */
    FObsSample MeasureStation(const UHazardEvidenceComponent* Station, const FDetectionSettings& Settings,
        float RangeLimitCm, float Now, FSightTestResult& OutSight) const;

    /** Projects a world point through the cached camera view to 0..1 viewport coordinates. False if behind the camera. */
    bool ProjectToViewport(const FVector& WorldPoint, FVector2D& OutUV) const;

    bool bPaused = false;
    float TimeSinceSample = 0.f;
    float PeakTurnRateSinceSample = 0.f;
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
    TArray<FObsSample> History;
    TArray<FVector2D> TurnRateHistory;
};
