// DemoSettingsSubsystem.h
// World-level hub for the demo.
// Step 1: the list of hazard stations.
// Step 2: the detection settings, a change event and the hd.* console commands.
// Step 3: one switch that shows or hides every visual.
// Step 4: the event log (entries, display filter, CSV export) and logging of settings changes.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HazardDemoTypes.h"
#include "DemoSettingsSubsystem.generated.h"

class UHazardEvidenceComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDetectionSettingsChanged, const FDetectionSettings&, NewSettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDemoLogAdded, const FDemoLogEntry&, Entry);

UCLASS()
class HAZARDDEMO_API UDemoSettingsSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;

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

    /** Replaces every setting; each value that changed is logged. */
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
    void SetShowVisuals(bool bShow);

    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Visuals")
    bool GetShowVisuals() const { return bShowVisuals; }

    // ---- Event log (step 4) ----

    /** Adds a line to the log, stamped with the current world time. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Log")
    void AddLog(EDemoLogCategory Category, const FString& Message);

    /** A copy of the log, oldest first. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Log")
    TArray<FDemoLogEntry> GetLog() const { return Log; }

    /** The log without a copy, for the overlay. */
    const TArray<FDemoLogEntry>& GetLogRef() const { return Log; }

    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Log")
    void ClearLog();

    /** Whether the on-screen log shows a category. The saved CSV always holds everything. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Log")
    void SetLogCategoryShown(EDemoLogCategory Category, bool bShown);

    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Log")
    bool IsLogCategoryShown(EDemoLogCategory Category) const;

    /** Writes the whole log to Saved/HazardDemo/Log_<date>_<time>.csv. Returns the full path, or empty on failure. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Log")
    FString SaveLogCsv() const;

    UPROPERTY(BlueprintAssignable, Category = "Hazard Demo|Log")
    FOnDemoLogAdded OnLogAdded;

    /** "SESSION", "SETTINGS", "CHECK", ... */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Log")
    static FString CategoryName(EDemoLogCategory Category);

    /** World seconds as mm:ss.s, e.g. 00:38.9. */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Log")
    static FString FormatClock(float Seconds);

    /** Oldest entries are dropped beyond this many. */
    static constexpr int32 MaxLogEntries = 20000;

private:
    /** Applies new settings, logs each changed field and broadcasts the change. */
    void ApplySettings(const FDetectionSettings& NewSettings);

    bool bShowVisuals = true;
    uint32 LogShownMask = 0xFFFFFFFF;

    UPROPERTY()
    FDetectionSettings Settings;

    UPROPERTY()
    TArray<TObjectPtr<UHazardEvidenceComponent>> Stations;

    TArray<FDemoLogEntry> Log;
};
