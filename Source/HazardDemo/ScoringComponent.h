// ScoringComponent.h
// Goes on the player character next to the observation and tablet components. Runs the evaluator:
//   - live after every capture, filing and deletion (pattern banner, practice verdicts)
//   - finally when the report is submitted (the summary)
// and turns results into text and colours for the widgets. The judging itself is all in FDetectionEvaluator.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HazardDemoTypes.h"
#include "ScoringComponent.generated.h"

class UObservationComponent;
class UInspectionTabletComponent;
class UDemoSettingsSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnReportEvaluated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPracticeVerdict, int32, Slot);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UScoringComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UScoringComponent();

    /** Practice mode: each flag's verdict appears as soon as it is classified. Results are labelled practice. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scoring")
    bool bPracticeMode = false;

    /** Re-run the pattern check after every capture, so the banner can appear during play (presenter tool). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scoring")
    bool bLivePatternCheck = true;

    UFUNCTION(BlueprintCallable, Category = "Scoring")
    void SetPracticeMode(bool bOn);

    /** Evaluates the current report under the current settings. Stores nothing. */
    UFUNCTION(BlueprintCallable, Category = "Scoring")
    FEvaluationResult EvaluateNow() const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    bool HasFinalResult() const { return bHasFinal; }

    /** The evaluation made when the report was submitted. */
    UFUNCTION(BlueprintCallable, Category = "Scoring")
    FEvaluationResult GetFinalResult() const { return FinalResult; }

    /** The final result if the report was submitted, otherwise the latest live one; null if neither exists. */
    const FEvaluationResult* GetLatestResult() const;

    /** The result for the flag in tablet slot Slot, from the latest evaluation. */
    UFUNCTION(BlueprintCallable, Category = "Scoring")
    bool GetFlagResult(int32 Slot, FFlagResult& OutResult) const;

    /** Verdict for a report entry, e.g. "VERIFIED HIT". Empty unless in practice mode or after submission. */
    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetVerdictText(int32 Slot) const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    FLinearColor GetVerdictColour(int32 Slot) const;

    /** One-line reason for a flag, e.g. "Verified hit: saw it and knew what it was". */
    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetFlagSummaryText(int32 Slot) const;

    /** The full reason chain for a flag, one labelled line per reason (use a monospaced font). */
    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetFlagChainText(int32 Slot) const;

    /** Rule version, settings label, time, and the practice label if any. */
    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetHeaderText() const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetStationsText() const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetMeasuresText() const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    FText GetPatternText() const;

    /** The pattern check raised something in the latest evaluation. */
    UFUNCTION(BlueprintPure, Category = "Scoring")
    bool IsPatternRaised() const;

    UFUNCTION(BlueprintPure, Category = "Scoring")
    static FLinearColor OutcomeColour(EFlagOutcome Outcome);

    /** Writes the latest evaluation as text to Saved/HazardDemo/Evaluation_<date>_<time>.txt. Returns the path, or empty. */
    UFUNCTION(BlueprintCallable, Category = "Scoring")
    FString SaveEvaluationText() const;

    /** Clears all results (session reset, step 7). */
    UFUNCTION(BlueprintCallable, Category = "Scoring")
    void ClearResults();

    /** The report was submitted and evaluated; open the summary. */
    UPROPERTY(BlueprintAssignable, Category = "Scoring")
    FOnReportEvaluated OnReportEvaluated;

    /** Practice mode: a flag's verdict is ready; refresh the report. */
    UPROPERTY(BlueprintAssignable, Category = "Scoring")
    FOnPracticeVerdict OnPracticeVerdict;

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION()
    void HandleCaptureTaken(int32 Slot);

    UFUNCTION()
    void HandleFlagFiled(int32 Slot);

    UFUNCTION()
    void HandleFlagDeleted(int32 Slot);

    UFUNCTION()
    void HandleReportSubmitted();

    TArray<FStationTruth> CollectTruth() const;
    void RunLive(int32 Slot, bool bAnnounceVerdict);
    void LogEvaluation(const FEvaluationResult& Result) const;
    const FFlagResult* FindFlagResult(int32 Slot) const;
    UDemoSettingsSubsystem* GetDemo() const;

    UPROPERTY(Transient)
    FEvaluationResult FinalResult;

    UPROPERTY(Transient)
    FEvaluationResult LiveResult;

    bool bHasFinal = false;
    bool bHasLive = false;
    bool bLivePatternWasRaised = false;

    TWeakObjectPtr<UObservationComponent> Observation;
    TWeakObjectPtr<UInspectionTabletComponent> Tablet;
};
