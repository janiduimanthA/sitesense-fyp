// Hazard Detection Demo: shared types.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "HazardDemoTypes.generated.h"

class AActor;

/**
 * Trace channel used by every line-of-sight test.
 * Must match the slot of the "HazardSight" entry in Config/DefaultEngine.ini.
 * ECC_GameTraceChannel1 is already taken by the template's Projectile channel, so HazardSight uses slot 2.
 */
#define ECC_HazardSight ECC_GameTraceChannel2

/** Which of its two visual versions a station shows. */
UENUM(BlueprintType)
enum class EHazardVariant : uint8
{
	Hazardous	UMETA(DisplayName = "Hazardous"),
	Safe		UMETA(DisplayName = "Safe")
};

/** Hazard types offered when classifying a flag. There is deliberately no "not sure" option. */
UENUM(BlueprintType)
enum class EHazardType : uint8
{
	MovingMachinery		UMETA(DisplayName = "Moving machinery"),
	FallingObject		UMETA(DisplayName = "Falling object"),
	FallFromHeight		UMETA(DisplayName = "Fall from height"),
	SlipOrTrip			UMETA(DisplayName = "Slip or trip"),
	Electrical			UMETA(DisplayName = "Electrical"),
	FireOrExplosion		UMETA(DisplayName = "Fire or explosion"),
	HazardousSubstance	UMETA(DisplayName = "Hazardous substance"),
	ManualHandling		UMETA(DisplayName = "Manual handling")
};

/** Consequences offered when classifying a flag. */
UENUM(BlueprintType)
enum class EHazardConsequence : uint8
{
	CutOrAmputation			UMETA(DisplayName = "Cut or amputation"),
	CrushInjury				UMETA(DisplayName = "Crush injury"),
	ImpactOrFracture		UMETA(DisplayName = "Impact or fracture"),
	Burn					UMETA(DisplayName = "Burn"),
	ElectricShock			UMETA(DisplayName = "Electric shock"),
	PoisoningOrIrritation	UMETA(DisplayName = "Poisoning or irritation"),
	StrainOrSprain			UMETA(DisplayName = "Strain or sprain")
};

/** Line-of-sight result for one sample point. */
USTRUCT(BlueprintType)
struct FSightPointResult
{
	GENERATED_BODY()

	/** The sample point, world space. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	FVector Point = FVector::ZeroVector;

	/** True when nothing was hit, or when the first hit lies inside the evidence box. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	bool bClear = false;

	/** True when the trace hit anything before the point, whether or not that counts as blocking. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	bool bHit = false;

	/** Where the first hit landed, when bHit. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	FVector HitLocation = FVector::ZeroVector;

	/** The actor hit first, when bHit. When the point is not clear, this is what blocked it. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	TObjectPtr<AActor> HitActor = nullptr;
};

/** Result of tracing from one eye position to every sample point of one station. */
USTRUCT(BlueprintType)
struct FSightTestResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	bool bValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	FName StationId;

	/** The eye position the traces started from. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	FVector Eye = FVector::ZeroVector;

	/** Distance from the eye to the closest point on the evidence box, in cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	float Distance = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	int32 NumClear = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	int32 NumPoints = 0;

	/** Visible share v = NumClear / NumPoints. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	float VisibleShare = 0.f;

	/** One entry per sample point, in the station's sample point order. */
	UPROPERTY(BlueprintReadOnly, Category = "Hazard|Sight")
	TArray<FSightPointResult> Points;
};
