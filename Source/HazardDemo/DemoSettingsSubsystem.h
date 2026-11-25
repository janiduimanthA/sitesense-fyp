// Hazard Detection Demo: per-world hub for stations, settings and the event log.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DemoSettingsSubsystem.generated.h"

class UHazardEvidenceComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnHazardStationsChanged);

/**
 * The demo's per-world hub.
 * Step 1: keeps the list of stations, which register themselves at BeginPlay.
 * Step 2 adds the threshold settings, presets and mode switches, and the event log.
 */
UCLASS()
class HAZARDDEMO_API UDemoSettingsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem of the world WorldContextObject lives in, or null outside a game world. */
	static UDemoSettingsSubsystem* Get(const UObject* WorldContextObject);

	void RegisterStation(UHazardEvidenceComponent* Station);
	void UnregisterStation(UHazardEvidenceComponent* Station);

	/** Every station in the world, sorted by station ID. */
	UFUNCTION(BlueprintPure, Category = "Hazard|Stations")
	TArray<UHazardEvidenceComponent*> GetStations() const;

	/** The station with this ID, or null. */
	UFUNCTION(BlueprintPure, Category = "Hazard|Stations")
	UHazardEvidenceComponent* FindStation(FName StationId) const;

	/** Fires when a station registers or unregisters. */
	UPROPERTY(BlueprintAssignable, Category = "Hazard|Stations")
	FOnHazardStationsChanged OnStationsChanged;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHazardEvidenceComponent>> Stations;
};
