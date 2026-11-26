// DemoSettingsSubsystem.h
// World-level hub for the demo.
// Step 1: the list of hazard stations.
// Step 2: the detection settings, a change event and the hd.* console commands.
// Step 3: one switch that shows or hides every visual.
// Step 4: the event log (entries, display filter, CSV export) and logging of settings changes.
// Step 7: edit sessions (a slider drag logs one line, not dozens), presets, GetSettingByName and hd.Preset.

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

    /** Reads one setting by its field name. False if the name is unknown. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    bool GetSettingByName(FName Name, float& OutValue) const;

    /** Every setting as "Name = value" lines. */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    FString DescribeSettings() const;

    /** "Demo defaults", "Preset Strict" or "Custom (3 changed)". */
    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    FString DescribeSettingsShort() const;

    // ---- Presets and edit sessions (step 7) ----

    /** Applies a preset from DetectionPresets by Id, e.g. "Strict". Logs the preset and each changed value. */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    bool ApplyPreset(FName PresetId);

    /**
     * Starts an edit session, e.g. when a slider is grabbed. Changes still apply and broadcast at once,
     * so rings move live, but nothing is logged until EndSettingsEdit, which logs the net change once.
     */
    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    void BeginSettingsEdit();

    UFUNCTION(BlueprintCallable, Category = "Hazard Demo|Settings")
    void EndSettingsEdit();

    UFUNCTION(BlueprintPure, Category = "Hazard Demo|Settings")
    bool IsEditingSettings() const { return EditDepth > 0; }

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
    /** Applies new settings, logs each changed field (unless an edit session is open) and broadcasts the change. */
    void ApplySettings(const FDetectionSettings& NewSettings);

    /** One SETTINGS line per field that differs, e.g. "MinSizeDeg 8 -> 12". */
    void LogSettingsDiff(const FDetectionSettings& Before, const FDetectionSettings& After);

    int32 EditDepth = 0;
    FDetectionSettings EditStart;

    bool bShowVisuals = true;
    uint32 LogShownMask = 0xFFFFFFFF;

    UPROPERTY()
    FDetectionSettings Settings;

    UPROPERTY()
    TArray<TObjectPtr<UHazardEvidenceComponent>> Stations;

    TArray<FDemoLogEntry> Log;
};
