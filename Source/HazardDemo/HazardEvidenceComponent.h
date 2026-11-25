// HazardEvidenceComponent.h
// The evidence box of one hazard station: a box you size around the hazardous feature,
// plus the station's ground truth and its sample points.

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "HazardDemoTypes.h"
#include "HazardEvidenceComponent.generated.h"

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UHazardEvidenceComponent : public UBoxComponent
{
    GENERATED_BODY()

public:
    UHazardEvidenceComponent();

    /** Short label used in every log line and on screen, e.g. "A". */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard")
    FName StationId = TEXT("A");

    /** Which version this station shows. Change it in the Details panel or with SetVariant. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard")
    EHazardVariant Variant = EHazardVariant::Hazardous;

    /** Ground truth used later by the evaluator. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard")
    EHazardType TrueType = EHazardType::FallingObject;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard")
    EHazardConsequence TrueConsequence = EHazardConsequence::HeadStrike;

    /** Per-station range limit in cm. 0 or less means "use the global setting" (added in step 2). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard|Limits", meta = (Units = "cm"))
    float MaxDistanceOverride = 0.f;

    /** How far the 8 corner points are pulled towards the centre: 0 = on the corner, 0.9 = almost at the centre. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard|Sample points", meta = (ClampMin = "0", ClampMax = "0.9"))
    float CornerInset = 0.2f;

    /** Component tag on the scene component that groups the hazardous version's meshes. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard|Visuals")
    FName HazardVisualTag = TEXT("HazardVisual");

    /** Component tag on the scene component that groups the safe version's meshes. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hazard|Visuals")
    FName SafeVisualTag = TEXT("SafeVisual");

    /**
     * Shows the version that matches Variant and hides the other.
     * Also switches the hidden version's collision off: hidden meshes still block traces otherwise.
     * Call it from the station Blueprint's Construction Script so the editor updates live.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard")
    void ApplyVariant();

    UFUNCTION(BlueprintCallable, Category = "Hazard")
    void SetVariant(EHazardVariant NewVariant);

    /**
     * World-space sample points. If any child scene components carry the tag "EvidencePoint",
     * their locations are used. Otherwise 15 points are generated: the centre, the 6 face centres
     * and the 8 corners pulled in by CornerInset.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard")
    void GetSamplePoints(TArray<FVector>& OutPoints) const;

    /** The 8 box corners in world space, for projecting the box to the screen. */
    UFUNCTION(BlueprintCallable, Category = "Hazard")
    void GetCorners(TArray<FVector>& OutCorners) const;

    /** Half the box diagonal in cm: the radius r used for apparent size. */
    UFUNCTION(BlueprintPure, Category = "Hazard")
    float GetBoundingRadius() const;

    /** Closest point on or inside the box to a world location; used for distance. */
    UFUNCTION(BlueprintPure, Category = "Hazard")
    FVector GetClosestPointOnBox(const FVector& WorldLocation) const;

    /** True if a world location lies inside the box, allowing ToleranceCm of slack on each side. */
    UFUNCTION(BlueprintPure, Category = "Hazard")
    bool IsInsideBox(const FVector& WorldLocation, float ToleranceCm = 2.f) const;

    /**
     * Re-applies the variant once the editor has restored this placed instance's own values.
     * Those arrive after the Construction Script has run, so the script alone sees the Blueprint default.
     */
    virtual void PostApplyToComponent() override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
