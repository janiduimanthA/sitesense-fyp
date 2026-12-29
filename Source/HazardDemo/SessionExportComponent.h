// SessionExportComponent.h
// Writes each session as machine-readable files for offline analysis (e.g. a Python ML pipeline):
//
//   Saved/HazardDemo/Sessions/<SessionId>/samples.csv    one row per raw observation sample (FObsSample)
//   Saved/HazardDemo/Sessions/<SessionId>/events.csv     the event log, as in Log_*.csv
//   Saved/HazardDemo/Sessions/<SessionId>/session.json   metadata, settings, station truth, episodes, flags, evaluation
//
// session.json is written last, so a folder without it is an incomplete export.
// Exports happen on submit, on session reset (before anything is cleared) and when play ends.
// Each export of the same session overwrites its folder, so the last one holds the most data.
// With -Backend=<url> (or BackendUrl) each export is also posted to the website's backend, which stores it, grades a
// submitted one and answers with the ML grade. The files above are still written, as a backup.
// The schema is documented in Docs/SessionExport_Schema.md; bump SchemaVersion when it changes.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HazardDemoTypes.h"
#include "SessionExportComponent.generated.h"

class UObservationComponent;
class UInspectionTabletComponent;
class UScoringComponent;
class UPresenterComponent;
class UDemoSettingsSubsystem;

/** The settings in force from Time onwards. */
USTRUCT(BlueprintType)
struct FSettingsChange
{
    GENERATED_BODY()

    /** World time in seconds. */
    UPROPERTY(BlueprintReadOnly, Category = "Export")
    float Time = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    FDetectionSettings Settings;
};

/** One station as it was when the session began: its answer key and where it stood. */
USTRUCT(BlueprintType)
struct FExportedStation
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    FName StationId;

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    EHazardVariant Variant = EHazardVariant::Hazardous;

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    EHazardType TrueType = EHazardType::FallingObject;

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    EHazardConsequence TrueConsequence = EHazardConsequence::HeadStrike;

    /** The station's own range limit in cm; 0 when the global setting applies. */
    UPROPERTY(BlueprintReadOnly, Category = "Export")
    float MaxDistanceOverrideCm = 0.f;

    /** Half the evidence box diagonal in cm (the r in alpha = 2 atan(r / d)). */
    UPROPERTY(BlueprintReadOnly, Category = "Export")
    float BoundingRadiusCm = 0.f;

    /** Evidence box centre, world cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Export")
    FVector BoxCentre = FVector::ZeroVector;

    /** Evidence box half-size, cm (unscaled extent times the component scale). */
    UPROPERTY(BlueprintReadOnly, Category = "Export")
    FVector BoxExtent = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Export")
    FRotator BoxRotation = FRotator::ZeroRotator;
};

/** A session's files were written. Reason as recorded in session.json; Folder is the full path. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSessionExported, const FString&, Reason, const FString&, Folder);

/** The backend answered an upload, or could not be reached (bOk false). Response is its JSON. */
DECLARE_MULTICAST_DELEGATE_FourParams(FOnSessionUploaded, const FString& /*SessionId*/, const FString& /*Reason*/, bool /*bOk*/, const FString& /*Response*/);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API USessionExportComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    USessionExportComponent();

    /** Written into every session.json. Bump when a field is added, renamed or changes meaning. */
    static constexpr int32 SchemaVersion = 1;

    /** Who played. Also set with -Participant=<id> on the command line or hd.Participant <id>. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    FString ParticipantId;

    /** Which training room, e.g. Helmet, HiVis, Fall. Also -Room=<id> or hd.Room <id>. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    FString RoomId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    bool bExportOnSubmit = true;

    /** Called by the presenter's session reset, before it clears anything. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    bool bExportOnReset = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    bool bExportOnEndPlay = true;

    /** Website backend to send sessions to, e.g. http://127.0.0.1:8080. Empty: files only. Also -Backend=<url>. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    FString BackendUrl;

    /** Longest wait for the backend, which grades a submitted session before it answers. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export", meta = (ClampMin = "5"))
    float UploadTimeoutSec = 75.f;

    /** Sub-folder of Saved/HazardDemo that holds one folder per session. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export")
    FString FolderName = TEXT("Sessions");

    /**
     * Writes the current session's three files. Reason is recorded in session.json ("submit", "reset", "end_play", "manual").
     * Skips a session with no samples and no flags unless bEvenIfEmpty. Returns the folder's full path, or empty.
     */
    UFUNCTION(BlueprintCallable, Category = "Export")
    FString ExportSession(const FString& Reason, bool bEvenIfEmpty = false);

    /** Starts a new session: a new id, start time, settings history and station snapshot. Called after a reset. */
    UFUNCTION(BlueprintCallable, Category = "Export")
    void BeginSession();

    UFUNCTION(BlueprintPure, Category = "Export")
    FString GetSessionId() const { return SessionId; }

    /** Saved/HazardDemo/<FolderName>/<SessionId>, relative to the project. */
    UFUNCTION(BlueprintPure, Category = "Export")
    FString GetSessionFolder() const;

    UFUNCTION(BlueprintPure, Category = "Export")
    bool IsUploadEnabled() const { return !BackendUrl.IsEmpty(); }

    FOnSessionUploaded OnSessionUploaded;

    /** After every successful export (the ML grader listens for "submit"). */
    UPROPERTY(BlueprintAssignable, Category = "Export")
    FOnSessionExported OnSessionExported;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UFUNCTION()
    void HandleSettingsChanged(const FDetectionSettings& NewSettings);

    UFUNCTION()
    void HandleReportEvaluated();

    UFUNCTION()
    void HandleSampled();

    /** Adds any station not yet in the snapshot. Never overwrites, so a shuffle before the reset export can't rewrite history. */
    void SnapshotNewStations();

    /** Posts the three files as multipart/form-data. The answer arrives through OnSessionUploaded. */
    void UploadSession(const FString& Reason, const FString& SessionJson, const FString& SamplesCsv, const FString& EventsCsv);

    bool HasContent() const;
    FString BuildSessionJson(const FString& Reason) const;
    FString BuildSamplesCsv() const;
    FString BuildEventsCsv() const;
    TArray<FStationTruth> SnapshotTruth() const;
    UDemoSettingsSubsystem* GetDemo() const;

    FString SessionId;
    int32 SessionIndex = 0;
    FDateTime SessionStartUtc;
    float SessionStartWorldTime = 0.f;
    int32 SnapshotStationCount = -1;

    UPROPERTY(Transient)
    TArray<FSettingsChange> SettingsHistory;

    UPROPERTY(Transient)
    TArray<FExportedStation> StationSnapshot;

    TWeakObjectPtr<UObservationComponent> Observation;
    TWeakObjectPtr<UInspectionTabletComponent> Tablet;
    TWeakObjectPtr<UScoringComponent> Scoring;
    TWeakObjectPtr<UPresenterComponent> Presenter;
};
