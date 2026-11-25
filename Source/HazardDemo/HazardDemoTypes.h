// HazardDemoTypes.h
// Shared enums, the trace channel, settings and records for the hazard detection demo.
// Step 2 adds FDetectionSettings and FObsSample.
// Step 3 moves the trace channel into HazardSightChannel.h and adds per-point results to FSightTestResult.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "HazardSightChannel.h"
#include "HazardDemoTypes.generated.h"

UENUM(BlueprintType)
enum class EHazardVariant : uint8
{
    Hazardous UMETA(DisplayName = "Hazardous"),
    Safe      UMETA(DisplayName = "Safe")
};

UENUM(BlueprintType)
enum class EHazardType : uint8
{
    FallingObject   UMETA(DisplayName = "Falling object"),
    FlyingParticles UMETA(DisplayName = "Flying particles"),
    SparksHotMetal  UMETA(DisplayName = "Sparks or hot metal"),
    Dust            UMETA(DisplayName = "Dust"),
    Noise           UMETA(DisplayName = "Noise"),
    LowHeadroom     UMETA(DisplayName = "Low headroom")
};

UENUM(BlueprintType)
enum class EHazardConsequence : uint8
{
    HeadStrike    UMETA(DisplayName = "Head strike"),
    EyeInjury     UMETA(DisplayName = "Eye injury"),
    HearingDamage UMETA(DisplayName = "Hearing damage"),
    LungDisease   UMETA(DisplayName = "Lung disease"),
    Burn          UMETA(DisplayName = "Burn")
};

/** Result of tracing from an eye position to every sample point of one station. */
USTRUCT(BlueprintType)
struct FSightTestResult
{
    GENERATED_BODY()

    /** Sample points with a clear line of sight from the eye. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    int32 Clear = 0;

    /** Sample points tested. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    int32 Total = 0;

    /** Clear / Total: the visible share "v" from the design. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    float VisibleShare = 0.f;

    /** Distance from the eye to the closest point on the evidence box, in cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    float DistanceCm = 0.f;

    /** The sample points tested, in world space (step 3: drawn as spheres). */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    TArray<FVector> Points;

    /** For each entry in Points: true if its line of sight was clear. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    TArray<bool> PointClear;
};

/**
 * Every threshold the demo uses, in one place.
 * Field names double as the names for the hd.Set console command.
 * Step 2 uses the sampling rate and the six check limits; later steps use the rest.
 */
USTRUCT(BlueprintType)
struct FDetectionSettings
{
    GENERATED_BODY()

    // ---- Sampling (step 2) ----

    /** Observation samples per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sampling", meta = (ClampMin = "1", ClampMax = "60"))
    float SampleRateHz = 10.f;

    // ---- The six checks (step 2) ----

    /** 1. In range: camera to the closest point on the evidence box, in cm. A station's own override wins. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0"))
    float MaxDistanceCm = 1000.f;

    /** 3. Near centre: largest angle between the camera's forward direction and the box centre, in degrees. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "180"))
    float CentreConeDeg = 8.f;

    /**
     * 4. Big enough: smallest apparent size, in degrees.
     * 8 degrees puts the size limit near 5 m for the step 1 evidence box (half-diagonal about 35 cm).
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "180"))
    float MinSizeDeg = 8.f;

    /** 5. Not blocked: smallest share of sample points with a clear line of sight, 0 to 1. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "1"))
    float MinVisibleShare = 0.5f;

    /** 6. Steady: largest camera turn rate, in degrees per second (peak since the previous sample). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0"))
    float MaxTurnRateDegPerSec = 30.f;

    // ---- Episodes and attended time (step 4) ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Episodes", meta = (ClampMin = "0"))
    float EpisodeMinSec = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Episodes", meta = (ClampMin = "0"))
    float AttendedMinSec = 1.0f;

    // ---- Tablet and flags (step 5) ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0"))
    float CaptureHoldSec = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0"))
    float CooldownSec = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "1"))
    int32 FlagBudget = 4;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0", ClampMax = "1"))
    float FramingMin = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0", ClampMax = "1"))
    float TargetFrameShare = 0.05f;
};

/**
 * One observation sample of one station. Holds the raw measures as well as the pass results,
 * so every check can be recomputed later under different thresholds.
 */
USTRUCT(BlueprintType)
struct FObsSample
{
    GENERATED_BODY()

    /** World time in seconds when the sample was taken. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float Time = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FName StationId;

    // ---- Raw measures ----

    /** Camera to the closest point on the evidence box, cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float DistanceCm = 0.f;

    /** The range limit in force for this station when sampled, cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float RangeLimitCm = 0.f;

    /** Angle between the camera's forward direction and the box centre, degrees. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float ThetaDeg = 0.f;

    /** Apparent size, 2 * atan(r / d), degrees. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float AlphaDeg = 0.f;

    /** Share of sample points with a clear line of sight, 0 to 1. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float VisibleShare = 0.f;

    /** Peak camera turn rate since the previous sample, degrees per second. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float TurnRateDegPerSec = 0.f;

    /** Whether the inspection tablet was raised (set from step 5). */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bTabletUp = false;

    // ---- Screen position, for the step 3 visuals (0..1 viewport coordinates) ----

    /** Box centre on screen; (-1, -1) when it is behind the camera. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenCentre = FVector2D(-1.0, -1.0);

    /** Bounds of the projected box corners that are in front of the camera. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenRectMin = FVector2D::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenRectMax = FVector2D::ZeroVector;

    // ---- Pass results under the settings in force when sampled ----

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bInRange = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bOnScreen = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bCentred = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bBigEnough = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bVisible = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bSteady = false;

    /** All six checks passed: an attended sample. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bAttended = false;
};
