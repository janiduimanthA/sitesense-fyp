// Hazard Detection Demo: the evidence box of a hazard station.

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "HazardDemoTypes.h"
#include "HazardEvidenceComponent.generated.h"

class UPrimitiveComponent;
class UHazardEvidenceComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHazardVariantChanged, UHazardEvidenceComponent*, Station);

/**
 * The evidence box of a hazard station: a measuring volume (no collision) sized to the hazardous
 * feature, not the whole object. Every observation measure is computed from it.
 *
 * It also carries the station's ID, variant and true answers, and switches the station's two
 * visual versions. The versions are found by component tag on the owning actor:
 *   HazardVisual  shown when the variant is Hazardous
 *   SafeVisual    shown when the variant is Safe
 * The hidden version is made invisible and has its collision switched off, so it never blocks sight.
 *
 * Sample points: the centre, the 6 face centres and the 8 corners pulled towards the centre (15).
 * Child scene components tagged EvidencePoint replace them, for irregular features.
 */
UCLASS(ClassGroup = (Hazard), meta = (BlueprintSpawnableComponent), DisplayName = "Hazard Evidence",
	HideCategories = (Collision, Physics, Navigation, HLOD, Mobile, Cooking, VirtualTexture, TextureStreaming, LOD))
class HAZARDDEMO_API UHazardEvidenceComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UHazardEvidenceComponent();

	static const FName HazardVisualTag;
	static const FName SafeVisualTag;
	static const FName EvidencePointTag;

	/** Short ID used in panels and logs, e.g. "A". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station")
	FName StationId = TEXT("A");

	/** Which version the station shows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station")
	EHazardVariant Variant = EHazardVariant::Hazardous;

	/** The hazard type a correct report names. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station")
	EHazardType TrueType = EHazardType::MovingMachinery;

	/** The consequence a correct report names. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station")
	EHazardConsequence TrueConsequence = EHazardConsequence::CutOrAmputation;

	/** Per-station range limit in cm. 0 uses the global d_max from the settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station", meta = (ClampMin = "0", Units = "cm"))
	float MaxDistanceOverride = 0.f;

	/** How far the 8 corner sample points are pulled towards the centre: 0 on the corners, 1 at the centre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station|Sampling", meta = (ClampMin = "0", ClampMax = "1"))
	float CornerPull = 0.2f;

	/** Slack for "the first hit lies inside the evidence box". The face-centre points sit exactly on the box surface. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard Station|Sampling", meta = (ClampMin = "0", Units = "cm"))
	float InsideTolerance = 2.f;

	/** Fires when SetVariant or FlipVariant changes the variant. */
	UPROPERTY(BlueprintAssignable, Category = "Hazard Station")
	FOnHazardVariantChanged OnVariantChanged;

	// --- Variant ---

	/** Shows the version that matches Variant and hides the other. Call it from the station's Construction Script. */
	UFUNCTION(BlueprintCallable, Category = "Hazard Station")
	void ApplyVariant();

	UFUNCTION(BlueprintCallable, Category = "Hazard Station")
	void SetVariant(EHazardVariant NewVariant);

	UFUNCTION(BlueprintCallable, Category = "Hazard Station")
	void FlipVariant();

	UFUNCTION(BlueprintPure, Category = "Hazard Station")
	bool IsHazardous() const { return Variant == EHazardVariant::Hazardous; }

	// --- Geometry: world space, cm ---

	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	FVector GetBoxCentre() const;

	/** Half the box diagonal: the r in alpha = 2 atan(r / d). */
	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	float GetHalfDiagonal() const;

	/** The 8 box corners. */
	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	TArray<FVector> GetCorners() const;

	/** The sample points: the hand-placed EvidencePoint children if there are any, otherwise the 15 generated points. */
	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	TArray<FVector> GetSamplePoints() const;

	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	bool HasCustomSamplePoints() const;

	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	FVector GetClosestPoint(const FVector& WorldPoint) const;

	/** Distance from WorldPoint to the closest point on the box; 0 inside it. */
	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	float GetDistanceTo(const FVector& WorldPoint) const;

	/** True when WorldPoint lies inside the box grown by Tolerance cm on every side. */
	UFUNCTION(BlueprintPure, Category = "Hazard Station|Geometry")
	bool IsInsideBox(const FVector& WorldPoint, float Tolerance = 0.f) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	void SetVersionActive(USceneComponent* VersionRoot, bool bActive);
	void GetCustomSamplePoints(TArray<FVector>& OutPoints) const;

	/** Collision setting of each primitive this component switched off, restored when its version is shown again. */
	TMap<TWeakObjectPtr<UPrimitiveComponent>, TEnumAsByte<ECollisionEnabled::Type>> SavedCollision;
};
