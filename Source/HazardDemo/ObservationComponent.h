// ObservationComponent.h
// Lives on the player pawn. Samples the six observation checks for every hazard station
// at the configured rate, keeps the raw history, and builds the step 2 text readout.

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

    /** Stops sampling, for example while a menu has focus, so menu time never counts as looking. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    void SetPaused(bool bInPaused);

    UFUNCTION(BlueprintPure, Category = "Observation")
    bool IsPaused() const { return bPaused; }

    /** The most recent sample of each station, in station order. */
    UFUNCTION(BlueprintCallable, Category = "Observation")
    TArray<FObsSample> GetLatestSamples() const;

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

    /** Fires after every sampling round; the readout panel refreshes on it. */
    UPROPERTY(BlueprintAssignable, Category = "Observation")
    FOnObservationSampled OnSampled;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    /** Takes one sample of every station. */
    void TakeSamples();

    /** Measures one station from the cached view. */
    FObsSample MeasureStation(const UHazardEvidenceComponent* Station, const FDetectionSettings& Settings,
        float RangeLimitCm, float Now) const;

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
    TArray<FObsSample> History;
};
