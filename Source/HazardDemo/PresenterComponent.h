// PresenterComponent.h
// Step 7: the presenter's tools. Goes on the player character next to the observation, tablet and scoring components.
//   - keys: Tab settings panel, F1 student view, F2 observer view, F3 practice, F5 reset, F6 shuffle, Enter submit
//   - settings panel and rescore panel (both built in C++)
//   - reset session: save the log, clear flags, results, samples and the log, return the player to the start
//   - shuffle: seeded and logged, so hd.Shuffle <seed> reproduces a layout
//   - observer view: an orbit camera, the cone, frustum and sight rays drawn in the world, and an inset of the
//     player's own view (drawn by the overlay from this component's render target)
// The player is measured exactly as before in every mode: the observation component reads the player's own camera.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "RescorePanelWidget.h"
#include "PresenterComponent.generated.h"

class ACameraActor;
class AActor;
class APlayerController;
class UCameraComponent;
class ULineBatchComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UDemoSettingsSubsystem;
class UObservationComponent;
class UInspectionTabletComponent;
class UScoringComponent;
class USessionExportComponent;
class UMLGraderComponent;
class USettingsPanelWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPresenterSessionReset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPresenterModeChanged);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UPresenterComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UPresenterComponent();

    // ---- Keys (read directly, so no input actions are needed) ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    bool bEnableKeys = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey SettingsKey = EKeys::Tab;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey StudentViewKey = EKeys::F1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey ObserverViewKey = EKeys::F2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey PracticeKey = EKeys::F3;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey ResetKey = EKeys::F5;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey ShuffleKey = EKeys::F6;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey SubmitKey = EKeys::Enter;

    /** Held in observer view: the mouse turns the player instead of orbiting the camera. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    FKey TurnPlayerKey = EKeys::LeftAlt;

    /**
     * In Play In Editor, F1 to F5 switch the view mode (wireframe, unlit, ...) through the engine's debug key bindings.
     * When set, those bindings are removed for this component's keys when play starts (this session only).
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Keys")
    bool bRemoveEngineDebugKeys = true;

    // ---- Session ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Session")
    bool bReturnPlayerToStart = true;

    /** Save the log (and the evaluation, if the report was submitted) before a reset clears them. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Session")
    bool bAutoSaveOnReset = true;

    /** Actors with this tag (e.g. Target Points) are the floor spots stations can be shuffled between. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Session")
    FName StationSpotTag = TEXT("StationSpot");

    /** Sampling stays paused this long after a reset, so the teleport back to the start is never measured as a turn. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Session", meta = (ClampMin = "0"))
    float ResumeDelaySec = 0.25f;

    /** Pause sampling while the settings panel is open, so time spent tuning never counts as looking. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Session")
    bool bPauseSamplingInSettings = true;

    // ---- Observer view ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "100"))
    float OrbitStartDistanceCm = 1400.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "-89", ClampMax = "0"))
    float OrbitStartPitchDeg = -50.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    float OrbitMinPitchDeg = -85.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    float OrbitMaxPitchDeg = -5.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    float OrbitMinDistanceCm = 300.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    float OrbitMaxDistanceCm = 4000.f;

    /** Degrees of orbit per unit of look input. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "0.01"))
    float OrbitDegreesPerUnit = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    bool bInvertOrbitPitch = false;

    /** Where the camera orbits: 0 = the middle of the stations, 1 = the player. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "0", ClampMax = "1"))
    float PivotFollowPlayer = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "0"))
    float ViewBlendSec = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "10", ClampMax = "120"))
    float ObserverFovDeg = 70.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    bool bDrawSightRays = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    bool bDrawCentreCone = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer")
    bool bDrawFrustum = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "10"))
    float FrustumLengthCm = 250.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "0"))
    float LineThicknessCm = 2.f;

    /** Width in pixels of the inset's render target; the height follows the screen's aspect ratio. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presenter|Observer", meta = (ClampMin = "160", ClampMax = "1920"))
    int32 InsetResolution = 640;

    // ---- Actions ----

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void ToggleSettingsPanel() { SetSettingsPanelOpen(!bSettingsOpen); }

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void SetSettingsPanelOpen(bool bOpen);

    UFUNCTION(BlueprintPure, Category = "Presenter")
    bool IsSettingsPanelOpen() const { return bSettingsOpen; }

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void ToggleStudentView() { SetStudentView(!IsStudentView()); }

    /** Student view hides every measurement (SetShowVisuals false); the tablet, report and practice label stay. */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void SetStudentView(bool bStudent);

    UFUNCTION(BlueprintPure, Category = "Presenter")
    bool IsStudentView() const;

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void ToggleObserverView() { SetObserverView(!bObserver); }

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void SetObserverView(bool bOn);

    UFUNCTION(BlueprintPure, Category = "Presenter")
    bool IsObserverView() const { return bObserver; }

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void TogglePracticeMode();

    /** Saves the log, clears flags, results, samples and the log, and returns the player to the start. */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void ResetSession() { ResetSessionWithNote(FString()); }

    /** As ResetSession; Note says what asked for it (e.g. "F5 key") and appears in "Session N started (Note)". */
    void ResetSessionWithNote(const FString& Note);

    /**
     * Redraws which stations are hazardous (keeping how many are) and/or moves stations between the StationSpot
     * targets, then resets. Seed < 0 picks a new seed. Returns the seed used; it is logged, and passing it again
     * with the same choices reproduces the layout.
     */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    int32 Shuffle(bool bVariants, bool bPositions, int32 Seed = -1);

    /** Evaluates under the current settings and shows it beside the result the session already has. */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void Rescore();

    UFUNCTION(BlueprintCallable, Category = "Presenter")
    void HideRescore();

    /** Submits the report (Enter). False while a flag waits for classification or if already submitted. */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    bool SubmitReport();

    /**
     * Call from the character's Look function before it turns the controller. In observer view the look input
     * orbits the observer camera instead, and this returns true: skip the normal look. Holding TurnPlayerKey
     * lets the input turn the player again.
     */
    UFUNCTION(BlueprintCallable, Category = "Presenter")
    bool ConsumeLookInput(FVector2D LookAxis);

    /** The player's view while observer view is on (null otherwise). Drawn as an inset by the overlay. */
    UFUNCTION(BlueprintPure, Category = "Presenter")
    UTextureRenderTarget2D* GetInsetTexture() const;

    UFUNCTION(BlueprintPure, Category = "Presenter")
    int32 GetSessionNumber() const { return SessionNumber; }

    /** The last rescore, or null if none since the last reset. */
    const FRescoreComparison* GetRescore() const { return bHasRescore ? &RescoreResult : nullptr; }

    /** A reset or shuffle cleared the session: refresh anything that lists flags (e.g. the report panel). */
    UPROPERTY(BlueprintAssignable, Category = "Presenter")
    FOnPresenterSessionReset OnSessionReset;

    /** Student, observer or practice mode changed. */
    UPROPERTY(BlueprintAssignable, Category = "Presenter")
    FOnPresenterModeChanged OnModeChanged;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    APlayerController* GetPC() const;
    UDemoSettingsSubsystem* GetDemo() const;
    void Log(EDemoLogCategory Category, const FString& Message) const;
    void SetStatus(const FString& Message);

    void RemoveEngineDebugKeys(APlayerController* PC);
    void PollKeys(APlayerController* PC);

    /** The presenter's own keys (settings, views, practice, reset, shuffle, submit). */
    TArray<FKey> GetPresenterKeys() const;

    /**
     * Key guard. Keys pressed while the level loads are queued and all arrive on the first frame after the load stall,
     * where they would fire as fresh presses (a stray F5 reset the session at startup). So presenter keys are ignored
     * until one full frame after the level has loaded: the map-loaded signal is PostLoadMapWithWorld, or, if that was
     * missed (e.g. in PIE), the first tick. The tick that sees it discards its presses, and polling starts on the next.
     */
    void HandlePostLoadMap(UWorld* LoadedWorld);
    void UpdateLevelReady(APlayerController* PC);
    void RecordStart(APlayerController* PC);
    void ReturnPlayerToStart();

    /** Pauses or resumes sampling for a named reason; through the tablet when there is one, so a hold is cancelled too. */
    void SetSamplingPaused(FName Reason, bool bPaused);
    void ResumeAfterReset();

    /** Closes the result panel and the classify menu, as their own buttons do, so they don't outlive the session. */
    void CloseReportPanels();

    TArray<AActor*> GatherSpots() const;
    int32 SpotNumberOf(const AActor* StationActor, const TArray<AActor*>& Spots) const;
    void LogStations();

    void EnsureInsetTarget();
    FVector ComputePivot() const;
    void UpdateObserver(float DeltaTime);
    void DrawObserverGeometry();

    UPROPERTY(Transient)
    TObjectPtr<USettingsPanelWidget> SettingsPanel;

    UPROPERTY(Transient)
    TObjectPtr<URescorePanelWidget> RescorePanel;

    UPROPERTY(Transient)
    TObjectPtr<ACameraActor> ObserverCamera;

    UPROPERTY(Transient)
    TObjectPtr<ULineBatchComponent> GeometryLines;

    UPROPERTY(Transient)
    TObjectPtr<USceneCaptureComponent2D> InsetCapture;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> InsetTarget;

    TWeakObjectPtr<UObservationComponent> Observation;
    TWeakObjectPtr<UInspectionTabletComponent> Tablet;
    TWeakObjectPtr<UScoringComponent> Scoring;
    TWeakObjectPtr<USessionExportComponent> Exporter;
    TWeakObjectPtr<UMLGraderComponent> MLGrader;
    TWeakObjectPtr<UCameraComponent> PlayerCamera;

    bool bSettingsOpen = false;
    bool bObserver = false;
    bool bRescoreShown = false;
    bool bHasRescore = false;
    bool bKeysCleaned = false;
    bool bHasStart = false;

    /** Presenter keys are polled only once this is true; see UpdateLevelReady. */
    bool bLevelReady = false;

    /** The level has finished loading (PostLoadMapWithWorld fired, or the first tick ran). */
    bool bLevelLoaded = false;

    FDelegateHandle PostLoadMapHandle;
    bool bPivotValid = false;

    FRescoreComparison RescoreResult;
    int32 SessionNumber = 1;

    FVector StartLocation = FVector::ZeroVector;
    FRotator StartRotation = FRotator::ZeroRotator;
    FRotator StartControlRotation = FRotator::ZeroRotator;

    float OrbitYaw = 0.f;
    float OrbitPitch = -50.f;
    float OrbitDistance = 1400.f;
    FVector SmoothedPivot = FVector::ZeroVector;

    FTimerHandle ResumeTimer;
};
