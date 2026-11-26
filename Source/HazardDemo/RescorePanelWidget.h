// RescorePanelWidget.h
// Step 7: Rescore. Compares the result the session already has (the submitted one, or the latest live one)
// with a fresh evaluation under the current settings, flag by flag, station by station and measure by measure.
// FRescoreComparison does the comparing (plain C++, no world access); URescorePanelWidget draws it.
// Rescoring never replaces the submitted result: it shows what these thresholds would have decided.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HazardDemoTypes.h"
#include "RescorePanelWidget.generated.h"

struct HAZARDDEMO_API FRescoreFlagRow
{
    int32 Number = 0;
    float Time = 0.f;
    bool bHasBefore = false;
    EFlagOutcome Before = EFlagOutcome::Pending;
    EFlagOutcome After = EFlagOutcome::Pending;
    bool bDuplicateBefore = false;
    bool bDuplicateAfter = false;
    bool bChanged = false;

    /** For a changed flag: the reason line that decided the change, e.g. "Evidence: 1.6 s attended before the hold < 2.0 s". */
    FString Why;
};

struct HAZARDDEMO_API FRescoreStationRow
{
    FName StationId;
    EHazardVariant Variant = EHazardVariant::Hazardous;
    bool bHasBefore = false;
    EStationOutcome Before = EStationOutcome::NeverSeen;
    EStationOutcome After = EStationOutcome::NeverSeen;
    bool bChanged = false;
};

struct HAZARDDEMO_API FRescoreMeasureRow
{
    FString Label;
    FString Before;
    FString After;
    bool bChanged = false;
};

struct HAZARDDEMO_API FRescoreComparison
{
    bool bHasBefore = false;

    /** The "before" result is the submitted one (true) or the latest live one (false). */
    bool bBeforeSubmitted = false;

    FEvaluationResult Before;
    FEvaluationResult After;

    /** "Demo defaults", "Preset Strict", or the evaluator's full "Custom: ..." label. */
    FString BeforeLabel;
    FString AfterLabel;

    TArray<FRescoreFlagRow> Flags;
    TArray<FRescoreStationRow> Stations;
    int32 ChangedFlags = 0;
    int32 ChangedStations = 0;

    static FRescoreComparison Build(const FEvaluationResult* InBefore, bool bInBeforeSubmitted, const FEvaluationResult& InAfter);

    /** A preset name when the settings match one, otherwise the evaluator's settings label. */
    static FString LabelFor(const FEvaluationResult& Result);

    TArray<FRescoreMeasureRow> MeasureRows() const;

    /** The whole comparison as plain text (console, log file). */
    FString ToText() const;

    /** The line that is shown under the tables: what rescoring can and cannot change. */
    static FString Footnote();
};

/**
 * Full-screen, click-through panel that draws an FRescoreComparison to the left of the settings panel.
 * Created and filled by the Presenter component; no Widget Blueprint is needed.
 */
UCLASS()
class HAZARDDEMO_API URescorePanelWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetComparison(const FRescoreComparison& InComparison);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescore", meta = (ClampMin = "8", ClampMax = "24"))
    // Step 8 tuning: 13 -> 11. The project UI scale is now 1.3, so this draws at 14.3 (was 13), and the Why column
    // keeps ~46 characters in the space left of the settings panel.
    int32 FontSize = 11;

    /** Screen width kept free on the right for the settings panel. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescore")
    float RightReserve = 500.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescore")
    float MaxWidth = 1040.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescore")
    float TopMargin = 72.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rescore")
    FLinearColor PanelColor = FLinearColor(0.02f, 0.02f, 0.03f, 0.88f);

    /** Colour of a station outcome, matching the flag outcome colours where they correspond. */
    static FLinearColor StationOutcomeColour(EStationOutcome Outcome);

protected:
    virtual void NativeConstruct() override;

    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
        bool bParentEnabled) const override;

private:
    FRescoreComparison Comparison;
    bool bHasComparison = false;
};
