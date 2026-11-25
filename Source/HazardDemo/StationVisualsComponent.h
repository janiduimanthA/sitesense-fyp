// StationVisualsComponent.h
// Goes on BP_HazardStation. Draws the station's in-level visuals:
//   - a solid floor ring where the range check flips
//   - a dashed floor ring where the size check flips
//   - the sample points, green where clear and red where blocked
//   - the evidence box outline, green when attended and red otherwise
// It reads the player's latest observation sample and the current settings every frame,
// so the rings resize as soon as a setting changes.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "StationVisualsComponent.generated.h"

class UHazardEvidenceComponent;
class UObservationComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FSightTestResult;

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UStationVisualsComponent : public USceneComponent
{
    GENERATED_BODY()

public:
    UStationVisualsComponent();

    // ---- Assets ----

    /** M_FloorRing: masked, unlit, with Color, Radius, LineWidth, Dashed and DashCount parameters. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals|Assets")
    TObjectPtr<UMaterialInterface> RingMaterial;

    /** M_DemoMarker: unlit, colour from per-instance custom data 0, 1 and 2. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals|Assets")
    TObjectPtr<UMaterialInterface> MarkerMaterial;

    /** A flat 100 cm plane facing up. Defaults to the engine's basic plane. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals|Assets")
    TObjectPtr<UStaticMesh> RingMesh;

    /** A 100 cm sphere. Defaults to the engine's basic sphere. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals|Assets")
    TObjectPtr<UStaticMesh> PointMesh;

    // ---- What to show ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
    bool bShowRangeRing = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
    bool bShowSizeRing = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
    bool bShowSamplePoints = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
    bool bShowBoxOutline = true;

    // ---- Look ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look", meta = (ClampMin = "0.5"))
    float RingLineWidthCm = 5.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look", meta = (ClampMin = "4"))
    float SizeRingDashCount = 48.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look", meta = (ClampMin = "0.5"))
    float PointDiameterCm = 5.f;

    /** Height of the rings above the station's root, which sits on the floor. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    float FloorOffsetCm = 1.f;

    /** Eye height used to size the rings until the player's camera is found. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    float FallbackEyeHeightCm = 160.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    FLinearColor PassColor = FLinearColor(0.10f, 0.85f, 0.30f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    FLinearColor FailColor = FLinearColor(0.95f, 0.20f, 0.15f);

    /** Box outline while attended but the episode is still under the minimum (step 4). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    FLinearColor AmberColor = FLinearColor(1.00f, 0.65f, 0.05f);

    /** Ring colour while the player is outside it. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals|Look")
    FLinearColor IdleColor = FLinearColor(0.80f, 0.80f, 0.80f);

    /** Horizontal radius of the range ring in cm, as last drawn (0 when hidden). */
    UFUNCTION(BlueprintPure, Category = "Visuals")
    float GetRangeRingRadius() const { return LastRangeRadius; }

    /** Horizontal radius of the size ring in cm, as last drawn (0 when hidden). */
    UFUNCTION(BlueprintPure, Category = "Visuals")
    float GetSizeRingRadius() const { return LastSizeRadius; }

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    void CreateParts();
    UStaticMeshComponent* MakeRing(const TCHAR* Name, TObjectPtr<UMaterialInstanceDynamic>& OutMid);
    UObservationComponent* ResolveObservation();
    void UpdateRing(UStaticMeshComponent* Ring, UMaterialInstanceDynamic* Mid, const FVector& Location,
        double HorizontalRadius, const FLinearColor& Colour, bool bShow, bool bDashed);
    void UpdatePoints(const FSightTestResult& Sight);

    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> RangeRing;

    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> SizeRing;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> SamplePoints;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> RangeMid;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SizeMid;

    TWeakObjectPtr<UHazardEvidenceComponent> Evidence;
    TWeakObjectPtr<UObservationComponent> Observation;
    int32 LastSampleRound = -1;
    float LastRangeRadius = 0.f;
    float LastSizeRadius = 0.f;
};
