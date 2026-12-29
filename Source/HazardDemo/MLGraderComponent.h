// MLGraderComponent.h
// Asks the Python ML pipeline (ml_pipeline/) for a grade after each submitted session and shows it in the
// Inspection result panel, under the rule grade.
//
// After the submit export, it runs in the background:
//   <PythonExe> -m sitesense_ml predict-session --session <export folder> --model-dir <ModelDir> --out <folder>/ml_grade.json
// and polls until the process ends (about 2 s), then reads ml_grade.json. The game never waits on it.
// The panel's "ML grade (model)" line reads "working", then the grade, or why there is none (no Python, no model, error).
//
// When sessions are sent to the website's backend (-Backend=), the backend grades them instead and its answer is shown.
// If it can't be reached, the grade falls back to the local Python above.
//
// Needs ml_pipeline/.venv and a trained model in ml_pipeline/out/model (see ml_pipeline/README.md).
// Without them it says so and does nothing else. The presenter adds this component when the pawn has none.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HAL/PlatformProcess.h"
#include "MLGraderComponent.generated.h"

class USessionExportComponent;
class UScoringComponent;
class FJsonObject;

UENUM(BlueprintType)
enum class EMLGradeState : uint8
{
    /** Nothing asked yet this session. */
    None,
    /** The Python process is running. */
    Working,
    /** A grade arrived. */
    Ready,
    /** The process failed or timed out; StatusDetail says why. */
    Failed,
    /** Python or the model is missing; StatusDetail says which. */
    Unavailable
};

USTRUCT(BlueprintType)
struct FMLStationGrade
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "ML")
    FString StationId;

    /** Most likely grade, 1-4. */
    UPROPERTY(BlueprintReadOnly, Category = "ML")
    int32 Grade = 0;

    /** Probability-weighted grade, 1.0-4.0. */
    UPROPERTY(BlueprintReadOnly, Category = "ML")
    float Expected = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMLGradeChanged, EMLGradeState, State);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UMLGraderComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UMLGraderComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML")
    bool bEnabled = true;

    /** Python to run. Empty: <Project>/ml_pipeline/.venv/Scripts/python.exe */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML")
    FString PythonExe;

    /** Folder holding the sitesense_ml package. Empty: <Project>/ml_pipeline */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML")
    FString PipelineDir;

    /** Trained model (model.txt, model_meta.json). Empty: <PipelineDir>/out/model */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML")
    FString ModelDir;

    /** The process is stopped and the grade reported as failed after this long. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML", meta = (ClampMin = "5"))
    float TimeoutSec = 60.f;

    /** Grades an export folder in the background. Called after the submit export. */
    UFUNCTION(BlueprintCallable, Category = "ML")
    void RequestGrade(const FString& SessionFolder);

    /** Forgets the grade (a new session started) and stops a running request. */
    UFUNCTION(BlueprintCallable, Category = "ML")
    void Clear();

    UFUNCTION(BlueprintPure, Category = "ML")
    EMLGradeState GetState() const { return State; }

    /** Session grade 1-4 (mean expected grade over stations, rounded), or 0 when there is none. */
    UFUNCTION(BlueprintPure, Category = "ML")
    int32 GetSessionGrade() const { return SessionGrade; }

    UFUNCTION(BlueprintPure, Category = "ML")
    TArray<FMLStationGrade> GetStationGrades() const { return StationGrades; }

    /** True when the model was trained on synthetic data, so the grade means nothing yet. */
    UFUNCTION(BlueprintPure, Category = "ML")
    bool IsModelSynthetic() const { return bModelSynthetic; }

    /** One line for the result panel, aligned with the rule grade line. Empty while State is None. */
    UFUNCTION(BlueprintPure, Category = "ML")
    FString GetStatusLine() const;

    UPROPERTY(BlueprintAssignable, Category = "ML")
    FOnMLGradeChanged OnGradeChanged;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    UFUNCTION()
    void HandleSessionExported(const FString& Reason, const FString& Folder);

    /** The backend's answer to the submit upload: its grade, or why it has none. */
    void HandleSessionUploaded(const FString& SessionId, const FString& Reason, bool bOk, const FString& Response);

    void ResetGrade();
    void ApplyResult(const FJsonObject& Json);

    FString ResolvePipelineDir() const;
    FString ResolvePython() const;
    FString ResolveModelDir() const;

    void Finish();
    bool ReadResult(const FString& Path);
    void SetState(EMLGradeState NewState, const FString& Detail = FString());
    void StopProcess();
    /** Puts the new line into an open result panel: it reads its text only when it opens. */
    void RefreshOpenPanels() const;
    void Log(const FString& Message) const;

    TWeakObjectPtr<USessionExportComponent> Exporter;
    TWeakObjectPtr<UScoringComponent> Scoring;

    EMLGradeState State = EMLGradeState::None;
    FString StatusDetail;
    int32 SessionGrade = 0;
    float SessionExpected = 0.f;
    TArray<FMLStationGrade> StationGrades;
    bool bModelSynthetic = false;

    /** Session the backend is grading, and its local folder for the fallback. Empty when not waiting. */
    FString AwaitedSessionId;
    FString AwaitedFolder;

    FProcHandle Process;
    FString ResultPath;
    double StartedSeconds = 0.0;
};
