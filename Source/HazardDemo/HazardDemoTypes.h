// HazardDemoTypes.h
// Shared enums, the trace channel and the sight test result for the hazard detection demo.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "HazardDemoTypes.generated.h"

/**
 * Trace channel used for every visibility check.
 * Must match the slot Unreal assigned to "HazardSight": open Config/DefaultEngine.ini,
 * find Name="HazardSight" under [/Script/Engine.CollisionProfile], and copy its Channel value here.
 * In this project slot 1 is taken by the template's Projectile channel, so HazardSight is slot 2.
 */
#define ECC_HazardSight ECC_GameTraceChannel2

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
};
