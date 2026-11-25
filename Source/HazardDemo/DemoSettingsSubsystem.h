// DemoSettingsSubsystem.h
// World-level hub for the demo.
// Step 1: the list of hazard stations.
// Step 2: the detection settings, a change event and the hd.* console commands.
// Step 4 adds the event log here.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HazardDemoTypes.h"
#include "DemoSettingsSubsystem.generated.h"

class UHazardEvidenceComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDetectionSettingsChanged, const FDetectionSettings&, NewSettings);

UCLASS()
class HAZARDDEMO_API UDemoSettingsSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    // ---- Stations ----

    /** Called by each evidence component at BeginPlay. */
    void RegisterStation(UHazardEvidenceComponent* Station);

    /** Called by each evidence component at EndPlay. */
    void UnregisterStation(UHazardEvidenceComponent* Station);

    /** Every station currently in play, sorted by Station Id. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo")
    TArray<UHazardEvidenceComponent*> GetStations() const;

    // ---- Settings ----

    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    FDetectionSettings GetSettings() const { return Settings; }

    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    void SetSettings(const FDetectionSettings& NewSettings);

    /** Back to the defaults in FDetectionSettings. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    void ResetSettings();

    /**
     * Sets one setting by its field name, e.g. "MaxDistanceCm". Works for float and int fields.
     * Returns false if the name is unknown.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    bool SetSettingByName(FName Name, float Value);

    /** Every setting as "Name = value" lines. */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    FString DescribeSettings() const;

    /** The range limit for a station: its own override if set, otherwise the global setting. */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    float GetRangeLimitFor(const UHazardEvidenceComponent* Station) const;

    /** Fires whenever any setting changes. */
    UPROPERTY(BlueprintAssignable, Category = "Hazard Demo|Settings")
    FOnDetectionSettingsChanged OnSettingsChanged;

    // ---- Visuals (step 3) ----

    /** Shows or hides every demo visual: station rings, points and outlines, and the overlay. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Visuals")
    void SetShowVisuals(bool bShow) { bShowVisuals = bShow; }

    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Visuals")
    bool GetShowVisuals() const { return bShowVisuals; }

private:
    bool bShowVisuals = true;

    UPROPERTY()
    FDetectionSettings Settings;

    UPROPERTY()
    TArray<TObjectPtr<UHazardEvidenceComponent>> Stations;
};
