// Hazard Detection Demo: line-of-sight test and step 1 test tools.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HazardDemoTypes.h"
#include "HazardSightLibrary.generated.h"

class AActor;
class UHazardEvidenceComponent;

UCLASS()
class HAZARDDEMO_API UHazardSightLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Traces on the HazardSight channel from Eye to each sample point of Station.
	 * A point is clear when nothing is hit, or when the first hit lies inside the evidence box:
	 * the feature itself counts as seen. A hit anywhere else, including the station's own table
	 * or the other station, is real occlusion.
	 * Pass the eye from the camera component the player renders from, and the player pawn as IgnoredActor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hazard|Sight")
	static FSightTestResult TraceStation(UHazardEvidenceComponent* Station, FVector Eye, AActor* IgnoredActor);

	/**
	 * Test tool. Traces every station from Eye and, for one frame, draws its box (red hazardous,
	 * green safe) and its sample points (green clear, red blocked), with distance and visible share.
	 * Call it every frame while a key is held.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hazard|Debug", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void DebugTraceAllStations(const UObject* WorldContextObject, FVector Eye, AActor* IgnoredActor);

	/** Test tool. Flips the variant of every station. */
	UFUNCTION(BlueprintCallable, Category = "Hazard|Debug", meta = (WorldContext = "WorldContextObject"))
	static void FlipAllVariants(const UObject* WorldContextObject);
};
