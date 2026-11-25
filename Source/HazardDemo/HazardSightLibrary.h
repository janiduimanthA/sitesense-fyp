// HazardSightLibrary.h
// Line-of-sight tests against hazard stations, plus two step 1 test tools.
// TraceStation is reused by the observation component in step 2.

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
};
