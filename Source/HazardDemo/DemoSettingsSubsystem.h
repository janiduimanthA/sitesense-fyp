// DemoSettingsSubsystem.h
// World-level hub for the demo.
// Step 1: keeps the list of hazard stations.
// Step 2 adds the detection settings and the event log here.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DemoSettingsSubsystem.generated.h"

class UHazardEvidenceComponent;

UCLASS()
class HAZARDDEMO_API UDemoSettingsSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    /** Called by each evidence component at BeginPlay. */
    void RegisterStation(UHazardEvidenceComponent* Station);

    /** Called by each evidence component at EndPlay. */
    void UnregisterStation(UHazardEvidenceComponent* Station);

    /** Every station currently in play. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo")
    TArray<UHazardEvidenceComponent*> GetStations() const;

private:
    UPROPERTY()
    TArray<TObjectPtr<UHazardEvidenceComponent>> Stations;
};
