// HazardSightLibrary.h
// Line-of-sight tests against hazard stations, plus two step 1 test tools.
// TraceStation is reused by the observation component in step 2.
// Step 3: TraceStation also returns per-point results, and ProjectToViewport01 is the one
// projection shared by the checks and the on-screen overlay.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HazardDemoTypes.h"
#include "HazardSightLibrary.generated.h"

class UHazardEvidenceComponent;

UCLASS()
class HAZARDDEMO_API UHazardSightLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Traces from Eye to every sample point of Station on the HazardSight channel.
     * A point is clear when nothing is hit, or when the first hit lies inside the evidence box
     * (the line reached the hazardous feature itself). IgnoredActor is normally the player pawn.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo", meta = (WorldContext = "WorldContextObject"))
    static FSightTestResult TraceStation(const UObject* WorldContextObject, const UHazardEvidenceComponent* Station,
        FVector Eye, const AActor* IgnoredActor, bool bDrawDebug);

    /**
     * Step 1 test tool. Traces every station, draws its box (red = hazardous, green = safe) and its
     * sample points (green = clear, red = blocked), and prints visible share and distance on screen.
     * Call it every frame while a key is held.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo", meta = (WorldContext = "WorldContextObject"))
    static void DebugTraceAllStations(const UObject* WorldContextObject, FVector Eye, const AActor* IgnoredActor);

    /** Step 1 test tool: swaps every station between its hazardous and safe version. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo", meta = (WorldContext = "WorldContextObject"))
    static void FlipAllVariants(const UObject* WorldContextObject);

    /**
     * The one projection used by both the checks and the overlay. Rotates WorldPoint into camera space
     * (X forward, Y right, Z up) and maps it to 0..1 viewport coordinates, keeping the horizontal field
     * of view fixed (Unreal's default). Returns false when the point is behind the camera.
     * OutCameraSpace, if given, always receives the camera-space point, even when behind.
     */
    static bool ProjectToViewport01(const FVector& ViewLocation, const FQuat& ViewRotation, double TanHalfHorizontalFov,
        double AspectRatio, const FVector& WorldPoint, FVector2D& OutUV, FVector* OutCameraSpace = nullptr);
};
